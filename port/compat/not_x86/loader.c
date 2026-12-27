/* Loads the embedded AArch64 game executable below 4 GB so its addresses fit in four bytes.
   Start with port_load for the app or main for the standalone program.
   Both call map_image to reserve space and copy the segments. Then prepare_image
   fixes the addresses, sets page permissions and finds the constructors.
   The host executable or app library can load anywhere. The build supplies the ELF image,
   its section headers and the relocations retained by lld's --emit-relocs. No player file is read. */

#define _GNU_SOURCE
#include "app_internal.h"
#include <dlfcn.h>
#include <elf.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/* Bionic's elf.h names the dynamic relocations. The embedded
   executable also keeps the linker's static AArch64 relocations. */
#ifndef R_AARCH64_ADR_PREL_PG_HI21
#define R_AARCH64_ADR_PREL_PG_HI21 275
#define R_AARCH64_ADD_ABS_LO12_NC 277
#define R_AARCH64_LDST8_ABS_LO12_NC 278
#define R_AARCH64_LDST16_ABS_LO12_NC 284
#define R_AARCH64_LDST32_ABS_LO12_NC 285
#define R_AARCH64_LDST64_ABS_LO12_NC 286
#define R_AARCH64_LDST128_ABS_LO12_NC 299
#define R_AARCH64_ADR_GOT_PAGE 311
#define R_AARCH64_LD64_GOT_LO12_NC 312
#endif

#ifdef PORT_APP
#ifdef __ANDROID__
#include <android/log.h>
#endif
static int mapped;
#endif

extern const unsigned char port_image[], port_image_end[];
static const Elf64_Ehdr *header;
static const Elf64_Shdr *sections;
static const Elf64_Phdr *parts;
static uintptr_t base, limit, slide;
static unsigned imports, relocated_abs32, relocated_abs64;

#define PAGE 0x4000ul
#define FLOOR(a) ((a) & -PAGE)
#define CEILING(a) FLOOR((a) + PAGE - 1)
#define FIRST_ALLOC 0x10000000ul /* Standalone PORT_VIRTUAL_START in runtime/memory_linux.h */

static _Noreturn void fail(const char *why)
{
	fprintf(stderr, "port loader: %s\n", why);
#ifdef PORT_APP
	port_load_failed(why);
#else
	exit(PORT_APP_FAILURE);
#endif
}

static const void *inside(size_t offset, size_t size)
{
	size_t length = (uintptr_t)port_image_end - (uintptr_t)port_image;
	if (offset > length || size > length - offset)
		fail("short embedded image");
	return port_image + offset;
}

static const char *text_at(const Elf64_Shdr *strings, size_t offset)
{
	const char *names = inside(strings->sh_offset, strings->sh_size);
	if (strings->sh_type != SHT_STRTAB || offset >= strings->sh_size || names[strings->sh_size - 1])
		fail("bad name table");
	return names + offset;
}

/* Check the range at its linked address, then return its address in the loaded image. */
static void *low(uintptr_t address, size_t size)
{
	if (address < base || address >= limit || size > limit - address)
		fail("address outside the low image");
	return (void *)(address + slide);
}

/* Return 1 if mmap reserves size inaccessible bytes at exactly at.
   Release any mapping elsewhere and return 0 on failure.
   An address hint works even on kernels that lack MAP_FIXED_NOREPLACE.
   Never replace a neighboring mapping, even in the test. */
static int reserve(uintptr_t at, size_t size)
{
	void *room = mmap((void *)at, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (room == (void *)at)
		return 1;
	if (room != MAP_FAILED)
		munmap(room, size);
	return 0;
}

#ifdef __ANDROID__
extern const struct port_import
{
	const char *name;
	void *address;
} port_imports[];

/* Call dlopen from libgame.so and keep its return address there.
   Bionic uses that address to choose a library namespace.
   It does not know about the low image. */
__attribute__((disable_tail_calls))
static void *app_dlopen(const char *name, int flags)
{
	return dlopen(name, flags);
}

static void *import_address(const char *name)
{
	if (!strcmp(name, "dlopen"))
		return app_dlopen;
	for (const struct port_import *p = port_imports; p->name; p++)
		if (!strcmp(p->name, name))
			return p->address;
	return NULL;
}
#else
/* Look up the name with RTLD_DEFAULT in place of RTLD_NEXT.
   Pass other handles through unchanged. RTLD_NEXT needs a caller known
   to the system linker. The low image has its own exit and pthread_create,
   but neither appears in the linker's list of loaded objects. */
static void *lookup(void *handle, const char *name)
{
	return dlsym(handle == RTLD_NEXT ? RTLD_DEFAULT : handle, name);
}

#endif

static void bind_name(const Elf64_Shdr *table, const Elf64_Rela *rel)
{
	const Elf64_Sym *symbols = inside(table->sh_offset, table->sh_size);
	const Elf64_Sym *symbol;
	const char *name;
	void *value;
	if (table->sh_type != SHT_DYNSYM || table->sh_link >= header->e_shnum ||
		ELF64_R_SYM(rel->r_info) >= table->sh_size / sizeof(*symbols))
		fail("bad import table");
	symbol = symbols + ELF64_R_SYM(rel->r_info);
	name = text_at(&sections[table->sh_link], symbol->st_name);
#ifdef __ANDROID__
	value = import_address(name);
#else
	value = !strcmp(name, "dlsym") ? (void *)lookup : dlsym(RTLD_DEFAULT, name);
#endif
	if (!value && ELF64_ST_BIND(symbol->st_info) != STB_WEAK)
	{
		fprintf(stderr, "port loader: missing %s\n", name);
		fail("missing import");
	}
	*(uintptr_t *)low(rel->r_offset, 8) = (uintptr_t)value + rel->r_addend;
	imports++;
}

/* Relocates a nonzero address in the image from its linked to its loaded position.
   The linker has included the addend. The slot may be unaligned, so memcpy
   reads and writes it. */
static void move_address(uintptr_t at, size_t size)
{
	void *slot = low(at, size);
	uint64_t value = 0;
	memcpy(&value, slot, size);
	if (!value)
		return;
	value = (uintptr_t)low(value, 1);
	memcpy(slot, &value, size);
	if (size == 4)
		relocated_abs32++;
	else
		relocated_abs64++;
}

static void relocate(const Elf64_Shdr *section)
{
	const Elf64_Rela *entries = inside(section->sh_offset, section->sh_size);
	size_t i;
	if (section->sh_info >= header->e_shnum || section->sh_link >= header->e_shnum ||
		section->sh_entsize != sizeof(*entries) || section->sh_size % sizeof(*entries))
		fail("bad relocation table");
	/* The other relocation sections describe debugging information. */
	if (!(section->sh_flags & SHF_ALLOC) && !(sections[section->sh_info].sh_flags & SHF_ALLOC))
		return;
	for (i = 0; i < section->sh_size / sizeof(*entries); i++)
	{
		const Elf64_Rela *rel = &entries[i];
		unsigned kind = ELF64_R_TYPE(rel->r_info);
		switch (kind)
		{
		case R_AARCH64_GLOB_DAT:
		case R_AARCH64_JUMP_SLOT:
			bind_name(&sections[section->sh_link], rel);
			break;
		case R_AARCH64_ABS32:
			move_address(rel->r_offset, 4);
			break;
		case R_AARCH64_ABS64:
			move_address(rel->r_offset, 8);
			break;
		/* Moving by whole pages leaves both distances and the low
		   twelve bits unchanged. External calls go through the local
		   procedure linkage table (PLT). */
		case R_AARCH64_NONE:
		case R_AARCH64_PREL32:
		case R_AARCH64_CALL26:
		case R_AARCH64_JUMP26:
		case R_AARCH64_ADR_PREL_PG_HI21:
		case R_AARCH64_ADR_GOT_PAGE:
		case R_AARCH64_ADD_ABS_LO12_NC:
		case R_AARCH64_LD64_GOT_LO12_NC:
		case R_AARCH64_LDST8_ABS_LO12_NC:
		case R_AARCH64_LDST16_ABS_LO12_NC:
		case R_AARCH64_LDST32_ABS_LO12_NC:
		case R_AARCH64_LDST64_ABS_LO12_NC:
		case R_AARCH64_LDST128_ABS_LO12_NC:
			break;
		default:
			fprintf(stderr, "port loader: unknown relocation %u at %#lx\n",
				kind, (unsigned long)rel->r_offset);
			fail("unknown relocation");
		}
	}
}

static void protect(const Elf64_Phdr *part, int mode)
{
	uintptr_t first = FLOOR(part->p_vaddr), end = CEILING(part->p_vaddr + part->p_memsz);
	void *where = low(first, end - first);
	if (mprotect(where, end - first, mode))
	{
		perror("port loader: mprotect");
		fail("cannot protect segment");
	}
}

static void check_header(void)
{
	header = inside(0, sizeof(*header));
	if (memcmp(header->e_ident, ELFMAG, SELFMAG) || header->e_machine != EM_AARCH64 ||
		header->e_ident[EI_CLASS] != ELFCLASS64 || header->e_ident[EI_DATA] != ELFDATA2LSB ||
		header->e_type != ET_EXEC || header->e_phentsize != sizeof(*parts) ||
		header->e_shentsize != sizeof(*sections) || header->e_shstrndx >= header->e_shnum)
		fail("wrong embedded image");
	parts = inside(header->e_phoff, header->e_phnum * sizeof(*parts));
	sections = inside(header->e_shoff, header->e_shnum * sizeof(*sections));
}

/* Check the load segments and find the range they occupy at their linked addresses.
   Set base to the first page address and limit to the address just past the last page.
   Reject thread-local storage segments, overlapping page ranges and segments that
   are both writable and executable. */
static void measure_segments(void)
{
	unsigned i;
	for (i = 0; i < header->e_phnum; i++)
	{
		const Elf64_Phdr *part = &parts[i];
		if (part->p_type == PT_TLS)
			fail("compile the host files with -femulated-tls");
		if (part->p_type != PT_LOAD)
			continue;
		if (part->p_align != PAGE || FLOOR(part->p_vaddr) < limit || part->p_filesz > part->p_memsz ||
			part->p_vaddr >= FIRST_ALLOC || part->p_memsz > FIRST_ALLOC - part->p_vaddr ||
			(part->p_flags & (PF_W | PF_X)) == (PF_W | PF_X))
			fail("unexpected load segment");
		if (!base)
			base = FLOOR(part->p_vaddr);
		limit = CEILING(part->p_vaddr + part->p_memsz);
	}
	if (!base || limit <= base)
		fail("no low image");
}

/* Reserve the entire image range and set slide to the difference between
   its loaded and linked addresses. The app uses port_find_space.
   The standalone program starts at the linked address and tries again
   at 1 MB intervals below FIRST_ALLOC. */
static void find_place(void)
{
#ifdef PORT_APP
	uintptr_t at = port_find_space(limit - base, reserve);
	if (!at)
	{
		char line[3700] = "no low address range for the image";
		port_low_map_text(line + strlen(line), sizeof(line) - strlen(line));
		fail(line);
	}
	slide = at - base;
	mapped = 1;
#else
	if (getenv("HALO2_PORT_TEST_OCCUPY") && !reserve(base, PAGE))
		fail("cannot occupy the first page for the test");
	while (!reserve(base + slide, limit - base))
	{
		slide += 0x100000;
		if (limit + slide > FIRST_ALLOC)
			fail("no low address range for the image");
	}
#endif
}

static void map_image(void)
{
	long page = sysconf(_SC_PAGESIZE);
	unsigned i;
	if (page != 4096 && page != PAGE)
		fail("unsupported page size");
	check_header();
	measure_segments();
	find_place();
	/* Only the segments become writable. Their tails start zeroed
	   and the gaps keep the reservation's PROT_NONE. */
	for (i = 0; i < header->e_phnum; i++)
	{
		const Elf64_Phdr *part = &parts[i];
		if (part->p_type != PT_LOAD)
			continue;
		protect(part, PROT_READ | PROT_WRITE);
		memcpy(low(part->p_vaddr, part->p_memsz), inside(part->p_offset, part->p_filesz), part->p_filesz);
	}
}

/* Relocate the image, set final page permissions and return the section
   that lists the constructors. The caller decides when to run them. */
static const Elf64_Shdr *prepare_image(void)
{
	const Elf64_Shdr *names = &sections[header->e_shstrndx], *starts = NULL;
	unsigned i;
	for (i = 0; i < header->e_shnum; i++)
	{
		const Elf64_Shdr *section = &sections[i];
		const char *name = text_at(names, section->sh_name);
		if (!strcmp(name, ".init_array"))
			starts = section;
		/* lld fills local entries in the global offset table (GOT) without
		   emitting relocations for them. Imported slots are still zero here. */
		if (!strcmp(name, ".got"))
		{
			uintptr_t *got = low(section->sh_addr, section->sh_size);
			for (size_t j = 0; j < section->sh_size / sizeof(*got); j++)
				if (got[j])
					got[j] = (uintptr_t)low(got[j], 1);
		}
	}
	for (i = 0; i < header->e_shnum; i++)
		if (sections[i].sh_type == SHT_RELA)
			relocate(&sections[i]);
	if (!starts || !relocated_abs32 || !relocated_abs64 || !imports || starts->sh_size % sizeof(void *))
		fail("missing constructors or relocations");

	/* Flush the instruction cache before making code executable.
	   Apply the read-only RELRO ranges after the segment permissions. */
	for (i = 0; i < header->e_phnum; i++)
	{
		const Elf64_Phdr *part = &parts[i];
		if (part->p_type == PT_LOAD)
		{
			if (part->p_flags & PF_X)
			{
				char *code = low(part->p_vaddr, part->p_memsz);
				__builtin___clear_cache(code, code + part->p_memsz);
			}
			protect(part, PROT_READ | (part->p_flags & PF_X ? PROT_EXEC :
				part->p_flags & PF_W ? PROT_WRITE : 0));
		}
	}
	for (i = 0; i < header->e_phnum; i++)
		if (parts[i].p_type == PT_GNU_RELRO)
			protect(&parts[i], PROT_READ);

	return starts;
}

#ifdef PORT_APP
/* Load the game and return its entry point. Put the constructor array in
   *starts and its length in *count. The caller decides when to run the
   constructors. The addresses remain valid until port_unload.
   Failure jumps back to launch in app.c. */
port_entry port_load(port_init **starts, size_t *count)
{
	base = limit = slide = imports = relocated_abs32 = relocated_abs64 = 0;
	map_image();
	const Elf64_Shdr *list = prepare_image();
	*starts = low(list->sh_addr, list->sh_size);
	*count = list->sh_size / sizeof(port_init);
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "halo2-port",
		"port loader: app %p, low %#lx..%#lx, slide %#lx, %u imports\n",
#else
	fprintf(stderr, "port loader: app %p, low %#lx..%#lx, slide %#lx, %u imports\n",
#endif
		port_image, base + slide, limit + slide, slide, imports);
	return low(header->e_entry, 1);
}

void port_unload(void)
{
	if (mapped)
		munmap((void *)(base + slide), limit - base);
	mapped = 0;
}
#else
int main(int count, char **args)
{
	unsigned i;
	map_image();
	const Elf64_Shdr *starts = prepare_image();
	/* As in glibc, pass all three arguments. memory.c needs the
	   environment. low_memory.c runs game_starts on a low stack. */
	void (**init)(int, char **, char **) = low(starts->sh_addr, starts->sh_size);
	int (*start)(int, char **) = low(header->e_entry, 1);
	fprintf(stderr,
		"port loader: PIE %p, low %#lx..%#lx, slide %#lx, %u words, %u pointers, %u imports, %lu starts\n",
		port_image, base + slide, limit + slide, slide, relocated_abs32, relocated_abs64, imports,
		starts->sh_size / sizeof(*init));
	for (i = 0; i < starts->sh_size / sizeof(*init); i++)
		init[i](count, args, environ);
	return start(count, args);
}
#endif
