/* port/macos/pass/guest_bias.cpp: an LLVM pass that redirects the game's memory accesses and indirect calls into
 * the Mac's address window because the system keeps the low 4 GB closed.
 * The arm64-32 build (port/compat/not_x86/arm64.py) runs the pass after the optimizer. The game keeps
 * computing and storing addresses in 4 bytes. Only where memory is reached, a load, a store, an atomic or a call
 * through a pointer, is the window's base added: a 64-bit pointer of address space 272 with GUEST_BIAS set. The base is
 * a multiple of 4 GB, so an address of the window cut to 4 bytes is the game's address again, and code that finds its
 * data from its own place (adrp) needs no change.
 *
 * An access the pass does not know stops the build: left alone it would reach the closed low addresses. */
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/NoFolder.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Plugins/PassPlugin.h"
#include "guest_bias.h"

using namespace llvm;

namespace {
struct GuestBiasPass : PassInfoMixin<GuestBiasPass> {
    static void refuse(const Instruction &at, const char *why) {
        errs() << "guest-bias: " << why << " in " << at.getFunction()->getName() << ": " << at << "\n";
        report_fatal_error("guest-bias: an access that cannot be moved into the window");
    }

    /* the address in the window that a pointer of the game's stands for */
    static Value *move(IRBuilder<NoFolder> &b, Value *pointer) {
        /* In assembly, so that the code writer learns nothing about the result. It takes a game address's upper half
           to be zero; but an address made by code that runs inside the window (adrp, the stack) has the base in it
           already, and an "or" turned into an "add" on that belief would add the base twice. */
        FunctionType *type = FunctionType::get(b.getInt64Ty(), {b.getInt32Ty()}, false);
        std::string text = "mov ${0:w}, ${1:w}\n\torr ${0:x}, ${0:x}, #" + std::to_string(GUEST_BIAS);
        Value *moved = b.CreateCall(type, InlineAsm::get(type, text, "=r,r", false),
                                    {b.CreatePtrToInt(pointer, b.getInt32Ty())});
        return b.CreateIntToPtr(moved, b.getPtrTy(272));
    }

    /* moves the address that an access reaches memory by */
    static void operand(Instruction &at, unsigned index) {
        Value *pointer = at.getOperand(index);
        if (pointer->getType()->getPointerAddressSpace() != 0)
            return;
        IRBuilder<NoFolder> b(&at);
        at.setOperand(index, move(b, pointer));
    }

    /* memcpy and its kin become calls of the image's own, which take the game's addresses (memory.s).
       The original instruction is erased. */
    static void library(MemIntrinsic &at) {
        Module &m = *at.getModule();
        IRBuilder<NoFolder> b(&at);
        Type *pointer = b.getPtrTy(), *word = b.getInt32Ty();
        Value *size = b.CreateZExtOrTrunc(at.getLength(), word);
        const char *name = isa<MemSetInst>(at) ? "memset" : isa<MemMoveInst>(at) ? "memmove" : "memcpy";
        Value *second = isa<MemSetInst>(at) ? b.CreateZExt(cast<MemSetInst>(at).getValue(), word)
                                            : cast<MemTransferInst>(at).getRawSource();
        FunctionCallee f = m.getOrInsertFunction(name, pointer, pointer, second->getType(), word);
        b.CreateCall(f, {at.getRawDest(), second, size})->addFnAttr(Attribute::NoBuiltin);
        at.eraseFromParent();
    }

    /* an assembly statement with no instructions that names one place: it only stops the optimizer, which has
       run by now */
    static bool barrier(const CallBase &call) {
        if (!cast<InlineAsm>(call.getCalledOperand())->getAsmString().empty() || !call.getType()->isVoidTy() ||
            call.arg_size() == 0)
            return false;
        for (const Value *a : call.args())
            if (!a->getType()->isPointerTy() || a != call.getArgOperand(0))
                return false;
        return true;
    }

    PreservedAnalyses run(Module &m, ModuleAnalysisManager &) {
        for (Function &f : m) {
            for (const Argument &a : f.args())
                if (a.hasByValAttr() || a.hasInAllocaAttr())
                    report_fatal_error("guest-bias: a byval parameter is read behind the pass's back");
            for (BasicBlock &block : f)
                for (Instruction &at : make_early_inc_range(block)) {
                    if (isa<LoadInst>(at))
                        operand(at, LoadInst::getPointerOperandIndex());
                    else if (isa<StoreInst>(at))
                        operand(at, StoreInst::getPointerOperandIndex());
                    else if (isa<AtomicRMWInst>(at))
                        operand(at, AtomicRMWInst::getPointerOperandIndex());
                    else if (isa<AtomicCmpXchgInst>(at))
                        operand(at, AtomicCmpXchgInst::getPointerOperandIndex());
                    else if (auto *mem = dyn_cast<MemIntrinsic>(&at))
                        library(*mem);
                    else if (auto *call = dyn_cast<CallBase>(&at)) {
                        if (call->isInlineAsm()) {
                            if (barrier(*call)) {
                                at.eraseFromParent();
                                continue;
                            }
                            for (Value *a : call->args())
                                if (a->getType()->isPointerTy())
                                    refuse(at, "an address handed to assembly");
                            continue;
                        }
                        for (unsigned i = 0; i < call->arg_size(); ++i)
                            if (call->isByValArgument(i) || call->isInAllocaArgument(i))
                                refuse(at, "a byval argument");
                        if (auto *intrinsic = dyn_cast<IntrinsicInst>(call)) {
                            if (intrinsic->isAssumeLikeIntrinsic())
                                continue;
                            if (intrinsic->getIntrinsicID() == Intrinsic::prefetch) {
                                at.eraseFromParent(); /* a hint only */
                                continue;
                            }
                            if (intrinsic->mayReadOrWriteMemory())
                                for (Value *a : call->args())
                                    if (a->getType()->isPtrOrPtrVectorTy())
                                        refuse(at, "an intrinsic with an address");
                            continue;
                        }
                        /* or the code writer expands a memcmp into loads of its own, behind the pass */
                        call->addFnAttr(Attribute::NoBuiltin);
                        Value *callee = call->getCalledOperand()->stripPointerCasts();
                        if (!isa<Function>(callee) && !isa<GlobalAlias>(callee)) {
                            IRBuilder<NoFolder> b(&at);
                            call->setCalledOperand(move(b, call->getCalledOperand()));
                        }
                    } else if (isa<VAArgInst>(at))
                        refuse(at, "va_arg");
                }
        }
        return PreservedAnalyses::none();
    }
    static bool isRequired() { return true; }
};
}

extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo() {
    return {LLVM_PLUGIN_API_VERSION, "guest-bias", "1", [](PassBuilder &pb) {
                pb.registerPipelineParsingCallback(
                    [](StringRef name, ModulePassManager &passes, ArrayRef<PassBuilder::PipelineElement>) {
                        if (name != "guest-bias")
                            return false;
                        passes.addPass(GuestBiasPass());
                        return true;
                    });
            }};
}
