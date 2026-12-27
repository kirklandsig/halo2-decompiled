/* port/macos/pass/host_bias.cpp adapts the port's native Mac C code to the game's addresses and calling conventions.
 * This is the second LLVM pass (clang -fpass-plugin). Start at run. It assigns shared variables their places in the
 * window, connects names to the game's image, defers constructors and adjusts how functions receive arguments.
 *
 * The game hands the host 4-byte addresses. macOS maps nothing below 4 GB in a 64-bit program. For memory accesses
 * the pass adds the window's base to addresses below 4 GB. It leaves the host's own addresses alone.
 * For indirect calls and pointer arguments to outside code, it also leaves values below least_address alone.
 * Small values can stand for actions such as signal handlers. The library handles passed to dlsym and dlclose
 * also stay unchanged. */
#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/NoFolder.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Plugins/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"
#include <algorithm>
#include <fstream>
#include <map>
#include "guest_bias.h"

using namespace llvm;

namespace {
/* an argument below this is no address: a small number that stands for something, such as a signal's action */
const uint64_t least_address = 0x10000;

struct HostBiasPass : PassInfoMixin<HostBiasPass> {
    /* Translate each base pointer once, where it is defined, and reuse it for fields, elements and loop steps.
       Rebuilding their offsets from the translated base keeps the test out of the loop. This works because
       an object and its parts lie on the same side of 4 GB. A game object fits in the window and the host
       has nothing below 4 GB. */
    struct Moved {
        Function &f;
        DenseMap<Value *, Value *> done{};

        /* pointer, with the base added when it is the game's: from least up to 4 GB */
        static Value *translate_if_in_range(IRBuilder<NoFolder> &b, Value *pointer, uint64_t least) {
            Value *value = b.CreatePtrToInt(pointer, b.getInt64Ty());
            Value *low = b.CreateICmpULT(b.CreateSub(value, b.getInt64(least)), b.getInt64(0x100000000ULL - least));
            Value *moved = b.CreateIntToPtr(b.CreateOr(value, b.getInt64(GUEST_BIAS)), pointer->getType());
            return b.CreateSelect(low, moved, pointer);
        }

        Value *of(Value *pointer) {
            auto found = done.find(pointer);
            if (found != done.end())
                return found->second;
            if (isa<AllocaInst>(pointer) || isa<GlobalValue>(pointer))
                return done[pointer] = pointer;
            if (auto *gep = dyn_cast<GetElementPtrInst>(pointer)) {
                /* A loop's phi selects the initial pointer or the previous iteration's step. Record the
                   copied step before following its base so the copied phi can refer back to it. */
                auto *copy = cast<GetElementPtrInst>(gep->clone());
                copy->setNoWrapFlags(GEPNoWrapFlags::none());
                copy->insertAfter(gep->getIterator());
                done[pointer] = copy;
                copy->setOperand(0, of(gep->getPointerOperand()));
                return copy;
            }
            if (auto *phi = dyn_cast<PHINode>(pointer)) {
                PHINode *copy = PHINode::Create(phi->getType(), phi->getNumIncomingValues(), "", phi->getIterator());
                done[pointer] = copy; /* a loop comes back to it */
                for (unsigned i = 0; i < phi->getNumIncomingValues(); ++i)
                    copy->addIncoming(of(phi->getIncomingValue(i)), phi->getIncomingBlock(i));
                return copy;
            }
            if (auto *select = dyn_cast<SelectInst>(pointer)) {
                Value *yes = of(select->getTrueValue()), *no = of(select->getFalseValue());
                IRBuilder<NoFolder> b(select);
                return done[pointer] = b.CreateSelect(select->getCondition(), yes, no);
            }
            IRBuilder<NoFolder> b(f.getContext());
            if (auto *at = dyn_cast<Instruction>(pointer)) {
                auto place = at->getInsertionPointAfterDef();
                if (!place) /* C has no such value */
                    report_fatal_error("host-bias: a pointer with no one place after it");
                b.SetInsertPoint(*place);
                b.SetCurrentDebugLocation(at->getDebugLoc());
            } else {
                b.SetInsertPoint(f.getEntryBlock().getFirstNonPHIOrDbgOrAlloca());
            }
            return done[pointer] = translate_if_in_range(b, pointer, 0);
        }
    };

    /* Only pointers in LLVM's default address space can refer to game memory here. */
    static bool is_default_pointer(Value *value) {
        Type *type = value->getType();
        return type->isPointerTy() && type->getPointerAddressSpace() == 0;
    }

    /* moves the address that an access reaches memory by */
    static void access(Moved &moved, Use &use) {
        Value *pointer = use.get();
        if (!is_default_pointer(pointer))
            return;
        use.set(moved.of(pointer));
    }

    /* moves an address that is handed to code this pass does not see, or called; what is below least stays */
    static void operand(Instruction &at, Use &use, uint64_t least) {
        Value *pointer = use.get();
        if (!is_default_pointer(pointer))
            return;
        const Value *base = pointer->stripInBoundsOffsets();
        if (isa<AllocaInst>(base) || isa<GlobalValue>(base))
            return;
        IRBuilder<NoFolder> b(&at);
        use.set(Moved::translate_if_in_range(b, pointer, least));
    }

    /* shared.h: the variable becomes the window's fixed place; the loader copies its nonzero initializer there
       before the port's other constructors */
    static void share(Module &m) {
        static const char *const names[] = {
#define SHARED(name) name,
#include "shared.h"
#undef SHARED
        };
        constexpr uint64_t shared_slot_bytes = 0x1000; // one slot per name, as in link_game.py
        uint64_t at = GUEST_BIAS | SHARED_AT;
        for (const char *name : names) {
            GlobalVariable *g = m.getNamedGlobal(name);
            if (!g)
                g = m.getNamedGlobal(std::string("\1") + name);
            if (g) {
                Constant *there = ConstantExpr::getIntToPtr(
                    ConstantInt::get(Type::getInt64Ty(m.getContext()), at), g->getType());
                if (g->hasInitializer() && !g->getInitializer()->isNullValue()) {
                    Type *type = g->getValueType();
                    auto *start = new GlobalVariable(m, type, true, GlobalValue::PrivateLinkage, g->getInitializer());
                    Function *copy = Function::Create(FunctionType::get(Type::getVoidTy(m.getContext()), false),
                                                      GlobalValue::InternalLinkage, "port_mac_share", m);
                    IRBuilder<> b(BasicBlock::Create(m.getContext(), "", copy));
                    b.CreateMemCpy(there, MaybeAlign(16), start, MaybeAlign(),
                                   m.getDataLayout().getTypeAllocSize(type));
                    b.CreateRetVoid();
                    appendToGlobalCtors(m, copy, 200);
                }
                g->replaceAllUsesWith(there);
                g->eraseFromParent();
            }
            at += shared_slot_bytes;
        }
    }

    /* Redirect references to declared game variables (?g_) and weak definitions in the port to their addresses
       in the game image. Only names in the address list qualify.
       build_host.py writes the list to the file named by HALO2_HOST_IMAGE_VARIABLES. Each line gives a name
       and an address. The image uses ~ in place of @.
       On Linux and Windows the linker replaces the port's weak definition with the game's definition.
       The Mac links the two programs separately. Without this step the port can keep its own empty variable
       or a function that does nothing. */
    static void reach(Module &m) {
        const char *list = getenv("HALO2_HOST_IMAGE_VARIABLES");
        if (!list)
            return;
        std::ifstream file(list);
        std::map<std::string, uint64_t> at;
        std::string name;
        uint64_t address;
        while (file >> name >> address)
            at[name] = address;
        auto there = [&](GlobalValue &g) -> Constant * {
            std::string plain = g.getName().str();
            plain.erase(0, plain.find_first_not_of('\1'));
            std::replace(plain.begin(), plain.end(), '@', '~');
            auto found = at.find(plain);
            if (found == at.end())
                return nullptr;
            return ConstantExpr::getIntToPtr(
                ConstantInt::get(Type::getInt64Ty(m.getContext()), GUEST_BIAS | found->second), g.getType());
        };
        for (GlobalVariable &g : make_early_inc_range(m.globals())) {
            bool use_image = g.isDeclaration() ? g.getName().contains("?g_") : g.hasWeakLinkage();
            if (!use_image)
                continue;
            if (Constant *image = there(g)) {
                g.replaceAllUsesWith(image);
                g.eraseFromParent();
            }
        }
        for (Function &f : make_early_inc_range(m)) {
            if (f.isDeclaration() || !f.hasWeakLinkage())
                continue;
            if (Constant *image = there(f)) {
                f.replaceAllUsesWith(image);
                f.eraseFromParent();
            }
        }
    }

    /* Moves constructor addresses into sections that the loader calls after loading the image.
       The port's constructors write into the image, so the system cannot run them at program startup.
       The loader runs the copies of shared variables before the other constructors. */
    static void later(Module &m) {
        GlobalVariable *list = m.getNamedGlobal("llvm.global_ctors");
        if (!list || !list->hasInitializer())
            return;
        SmallVector<GlobalValue *, 8> kept;
        if (auto *entries = dyn_cast<ConstantArray>(list->getInitializer()))
            for (Use &entry : entries->operands()) {
                auto *fields = cast<ConstantStruct>(entry.get());
                auto *call = dyn_cast<Function>(fields->getOperand(1)->stripPointerCasts());
                if (!call)
                    continue;
                auto *pointer = new GlobalVariable(m, call->getType(), false, GlobalValue::PrivateLinkage, call);
                pointer->setSection(call->getName().starts_with("port_mac_share") ? "__DATA,port_first"
                                                                                 : "__DATA,port_ctors");
                kept.push_back(pointer);
            }
        list->eraseFromParent();
        appendToUsed(m, kept);
    }

    /* Removes assumptions about the upper bits of arguments to functions that other files can call.
       Apple's rules require the caller to fill those bits for a bool or a short. The game's ELF rules leave them
       unspecified. Report functions that may also need arguments on the stack, where the two rules differ. */
    static void widths(Function &f) {
        if (f.isDeclaration() || f.hasLocalLinkage())
            return;
        unsigned words = 0, reals = 0;
        for (Argument &a : f.args()) {
            a.removeAttr(Attribute::ZExt);
            a.removeAttr(Attribute::SExt);
            (a.getType()->isFPOrFPVectorTy() ? reals : words)++;
        }
        /* past eight the two rules lay the stack out differently */
        if (words > 8 || reals > 8)
            errs() << "many-arguments " << f.getName() << "\n";
    }

    PreservedAnalyses run(Module &m, ModuleAnalysisManager &) {
        share(m);
        reach(m);
        later(m);
        for (Function &f : m)
            widths(f);
        for (Function &f : m) {
            if (f.isDeclaration())
                continue;
            /* the accesses are listed first: the pass adds instructions of its own behind them */
            SmallVector<Instruction *, 64> all;
            for (BasicBlock &block : f)
                for (Instruction &at : block)
                    all.push_back(&at);
            Moved moved{f};
            for (Instruction *one : all) {
                Instruction &at = *one;
                if (isa<LoadInst>(at))
                    access(moved, at.getOperandUse(LoadInst::getPointerOperandIndex()));
                else if (isa<StoreInst>(at))
                    access(moved, at.getOperandUse(StoreInst::getPointerOperandIndex()));
                else if (isa<AtomicRMWInst>(at))
                    access(moved, at.getOperandUse(AtomicRMWInst::getPointerOperandIndex()));
                else if (isa<AtomicCmpXchgInst>(at))
                    access(moved, at.getOperandUse(AtomicCmpXchgInst::getPointerOperandIndex()));
                else if (auto *mem = dyn_cast<MemIntrinsic>(&at)) {
                    access(moved, mem->getArgOperandUse(0));
                    if (isa<MemTransferInst>(mem))
                        access(moved, mem->getArgOperandUse(1));
                } else if (auto *call = dyn_cast<CallBase>(&at)) {
                    if (call->isInlineAsm() || isa<IntrinsicInst>(call))
                        continue;
                    Function *direct = dyn_cast<Function>(call->getCalledOperand()->stripPointerCasts());
                    if (!direct) {
                        call->removeRetAttr(Attribute::ZExt);
                        call->removeRetAttr(Attribute::SExt);
                        operand(at, call->getCalledOperandUse(), least_address);
                    }
                    /* Translate pointer arguments for indirect calls and for outside functions whose names
                       do not start with port_. These functions may run without this pass.
                       Leave the first argument of direct calls to dlsym and dlclose alone. The system
                       combines two addresses into a library handle. Its upper half can be zero. */
                    bool handle = direct && (direct->getName() == "dlsym" || direct->getName() == "dlclose");
                    if (!direct || (direct->isDeclaration() && !direct->getName().starts_with("port_")))
                        for (unsigned i = handle ? 1 : 0; i < call->arg_size(); ++i)
                            operand(at, call->getArgOperandUse(i), least_address);
                }
            }
        }
        for (Function &f : m)
            if (!f.isDeclaration() && verifyFunction(f, &errs()))
                report_fatal_error("host-bias: the pass left a function that is not right");
        return PreservedAnalyses::none();
    }
    static bool isRequired() { return true; }
};
}

extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo() {
    return {LLVM_PLUGIN_API_VERSION, "host-bias", "1", [](PassBuilder &pb) {
                pb.registerOptimizerLastEPCallback(
                    [](ModulePassManager &passes, OptimizationLevel, ThinOrFullLTOPhase) {
                        passes.addPass(HostBiasPass());
                    });
            }};
}
