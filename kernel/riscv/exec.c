/* Processes on RISC-V: the counterpart of task.c, with parts of its code.
   A program is a 64-bit RISC-V ELF file (static-pie), whatever its extension is. DOS loads
   it in one memory block: PSP, image, bss, stack. It starts in U-mode with a0 = address of
   the PSP and sp = the end of the block. */

#include "portab.h"
#include "globals.h"
#include "riscv.h"

#define ENV_KEEPFREE 0x83       /* string count, program name */
#define MAXENV 32768u
#define DEFAULT_STACK 0x10000ul
#define MAX_DEPTH 12            /* every level uses some of the kernel stack */
#define UP(a, b) (((a) + (b) - 1) & ~((b) - 1))
#define TOUPPER(c) ((c) >= 'a' && (c) <= 'z' ? (c) - 32 : (c))

typedef unsigned long u64;

struct elf_header {
  UBYTE magic[4], class, data, version, abi[9];
  UWORD type, machine;
  ULONG version2;
  u64 entry, phoff, shoff;
  ULONG flags;
  UWORD ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};
struct elf_segment {
  ULONG type, flags;
  u64 offset, vaddr, paddr, filesz, memsz, align;
};
struct elf_rela {
  u64 offset, info;
  long addend;
};
_Static_assert(sizeof(struct elf_header) == 64 && sizeof(struct elf_segment) == 56, "elf");

enum { PT_LOAD = 1, PT_DYNAMIC = 2, PT_GNU_STACK = 0x6474e551 };
enum { DT_RELA = 7, DT_RELASZ = 8, DT_JMPREL = 23, DT_PLTRELSZ = 2 };
#define MAX_SEGMENTS 16

static int depth;

VOID new_psp(seg para, seg cur)
{
  psp *p = MK_FP(para, 0);

  fmemcpy(p, MK_FP(cur, 0), sizeof(psp));
  p->ps_isv22 = getvec(0x22);
  p->ps_isv23 = getvec(0x23);
  p->ps_isv24 = getvec(0x24);
  p->ps_retdosver = (os_setver_minor << 8) + os_setver_major;
}

VOID child_psp(seg para, seg cur, int end)
{
  psp *p = MK_FP(para, 0), *q = MK_FP(cur, 0);
  int i;

  new_psp(para, cur);
  p->ps_parent = cu_psp;
  p->ps_prevpsp = q;
  p->ps_size = end;
  p->ps_maxfiles = 20;
  memset(p->ps_files, 0xff, 20);
  p->ps_filetab = p->ps_files;
  for (i = 0; i < 20 && i < q->ps_maxfiles; i++)
    if (CloneHandle(i) >= 0)
      p->ps_files[i] = q->ps_filetab[i];
  p->ps_fcb1.fcb_drive = p->ps_fcb2.fcb_drive = 0;
  memset(p->ps_fcb1.fcb_fname, ' ', FNAME_SIZE + FEXT_SIZE);
  memset(p->ps_fcb2.fcb_fname, ' ', FNAME_SIZE + FEXT_SIZE);
  p->ps_cmd.ctCount = 0;
  p->ps_cmd.ctBuffer[0] = 0xd;
}

/* copy the environment and add the full name of the program; *env = segment of the MCB */
static COUNT child_env(PARA env_seg, seg *env, const char *name)
{
  PARA from = env_seg ? env_seg : ((psp *)MK_FP(cu_psp, 0))->ps_environ;
  const char *src = from ? MK_FP(from, 0) : "\0";
  unsigned size = 0;
  char *dest;
  COUNT rc;

  while (src[size] || src[size + 1])
    if (++size >= MAXENV - ENV_KEEPFREE)
      return DE_INVLDENV;
  size += 2;
  rc = truename(name, PriPathName, CDS_MODE_SKIP_PHYSICAL);
  if (rc < SUCCESS)
    return rc;
  rc = DosMemAlloc((size + ENV_KEEPFREE + 15) / 16, mem_access_mode, env, NULL);
  if (rc < 0)
    return rc;
  dest = MK_FP(*env + 1, 0);
  memcpy(dest, src, size);
  dest += size;
  *(UWORD *)dest = 1;
  strcpy(dest + 2, PriPathName);
  return SUCCESS;
}

static int read_at(COUNT fd, u64 offset, void *buf, u64 size)
{
  return size <= 0x7fffffff && offset <= 0x7fffffff - size && SftSeek(fd, offset, 0) == SUCCESS
      && DosRWSft(fd, size, buf, XFR_READ) == (long)size;
}

struct image {
  struct elf_segment s[MAX_SEGMENTS];
  int count;
  u64 entry, low, high, align, stack;
};

/* read and check the headers */
static COUNT read_headers(COUNT fd, struct image *im)
{
  struct elf_header h;
  int i;

  if (!read_at(fd, 0, &h, sizeof(h)) || memcmp(h.magic, "\177ELF\2\1", 6) != 0
      || h.machine != 243 || h.type != 3 || h.phentsize != sizeof(im->s[0])
      || h.phnum > MAX_SEGMENTS
      || !read_at(fd, h.phoff, im->s, h.phnum * sizeof(im->s[0])))
    return DE_INVLDFMT;
  im->count = h.phnum;
  im->entry = h.entry;
  im->low = ~0ul;
  im->high = 0;
  im->align = 16;
  im->stack = DEFAULT_STACK;
  for (i = 0; i < im->count; i++)
  {
    struct elf_segment *s = &im->s[i];

    if (s->type == PT_GNU_STACK && s->memsz)
      im->stack = s->memsz;
    if (s->type != PT_LOAD)
      continue;
    if (s->filesz > s->memsz || s->memsz > 0x7fffffff || s->vaddr > 0x7fffffff
        || (s->align & (s->align - 1)) || s->align > 0x10000)
      return DE_INVLDFMT;
    if (s->vaddr < im->low)
      im->low = s->vaddr;
    if (s->vaddr + s->memsz > im->high)
      im->high = s->vaddr + s->memsz;
    if (s->align > im->align)
      im->align = s->align;
  }
  im->low &= ~(im->align - 1);
  if (im->high <= im->low || im->entry < im->low || im->entry >= im->high
      || im->stack > 0x7fffffff)
    return DE_INVLDFMT;
  return SUCCESS;
}

/* is addr..addr+size inside the image? Written so that it can not overflow */
static int inside(const struct image *im, u64 addr, u64 size)
{
  return addr >= im->low && addr <= im->high && size <= im->high - addr;
}

/* base: what to add to an address in the file */
static COUNT load_image(COUNT fd, struct image *im, u64 base)
{
  u64 rela[2] = { 0, 0 }, size[2] = { 0, 0 };
  int i, t;

  memset((void *)(base + im->low), 0, im->high - im->low);
  for (i = 0; i < im->count; i++)
    if (im->s[i].type == PT_LOAD && im->s[i].filesz
        && !read_at(fd, im->s[i].offset, (void *)(base + im->s[i].vaddr), im->s[i].filesz))
      return DE_INVLDDATA;

  for (i = 0; i < im->count; i++)
  {
    const u64 *d, *end;

    if (im->s[i].type != PT_DYNAMIC)
      continue;
    if (!inside(im, im->s[i].vaddr, im->s[i].memsz))
      return DE_INVLDFMT;
    d = (const u64 *)(base + im->s[i].vaddr);
    for (end = d + im->s[i].memsz / 8; d + 1 < end && d[0]; d += 2)
      switch (d[0])
      {
        case DT_RELA: rela[0] = d[1]; break;
        case DT_RELASZ: size[0] = d[1]; break;
        case DT_JMPREL: rela[1] = d[1]; break;
        case DT_PLTRELSZ: size[1] = d[1]; break;
      }
  }
  for (t = 0; t < 2; t++)
  {
    const struct elf_rela *r = (const struct elf_rela *)(base + rela[t]);
    u64 n = size[t] / sizeof(*r);

    if (n && !inside(im, rela[t], size[t]))
      return DE_INVLDFMT;
    for (; n--; r++)
    {
      if (r->info == 0)
        continue;
      /* only R_RISCV_RELATIVE: programs have no shared libraries */
      if (r->info != 3 || !inside(im, r->offset, 8))
        return DE_INVLDFMT;
      *(u64 *)(base + r->offset) = base + r->addend;
    }
  }
  return SUCCESS;
}

static void name_mcb(mcb *m, const char *name)
{
  const char *p = name;
  unsigned i;

  for (; *p; p++)
    if (*p == ':' || *p == '/' || *p == '\\')
      name = p + 1;
  memset(m->m_name, 0, sizeof(m->m_name));
  for (i = 0; i < sizeof(m->m_name) && name[i] && name[i] != '.'; i++)
    m->m_name[i] = TOUPPER(name[i]);
}

/* INT 21h/4B00h: returns when the program has ended */
COUNT DosExec(COUNT mode, exec_blk *ep, BYTE *name)
{
  exec_blk eb = *ep;
  struct image im;
  seg env, block;
  PARA size, parent = cu_psp;
  void *old_dta = dta;
  iregs *old_user_r = user_r;
  BYTE old_indos = InDOS;
  UWORD old_ax = Int21AX;
  u64 start, end;
  psp *p;
  COUNT rc, fd;

  if (mode != 0)                /* no "load only" and no overlays yet */
    return DE_INVLDFUNC;
  if (depth >= MAX_DEPTH)
    return DE_NOMEM;
  if (IsDevice(name))
    return DE_FILENOTFND;
  fd = (short)DosOpenSft(name, O_LEGACY | O_OPEN | O_RDONLY, 0);
  if (fd < 0)
    return fd;

  rc = read_headers(fd, &im);
  if (rc != SUCCESS)
    goto close;
  rc = child_env(eb.exec.env_seg, &env, name);
  if (rc != SUCCESS)
    goto close;
  size = (sizeof(psp) + im.align + (im.high - im.low) + UP(im.stack, 16ul) + 15) / 16;
  rc = DosMemAlloc(size, mem_access_mode, &block, NULL);
  if (rc != SUCCESS)
    goto free_env;
  start = UP(((u64)(block + 1) << 4) + sizeof(psp), im.align);
  end = (u64)(block + 1 + size) << 4;
  rc = load_image(fd, &im, start - im.low);
  if (rc != SUCCESS)
  {
    DosMemFree(block);
free_env:
    DosMemFree(env);
close:
    DosCloseSft(fd, FALSE);
    return rc;
  }
  DosCloseSft(fd, FALSE);

  child_psp(block + 1, cu_psp, block + 1 + size);
  p = MK_FP(block + 1, 0);
  if (eb.exec.cmd_line)
    memcpy(&p->ps_cmd, eb.exec.cmd_line, sizeof(CommandTail));
  if (eb.exec.fcb_1 && eb.exec.fcb_1 != (fcb *)-1)
    memcpy(&p->ps_fcb1, eb.exec.fcb_1, 16);
  if (eb.exec.fcb_2 && eb.exec.fcb_2 != (fcb *)-1)
    memcpy(&p->ps_fcb2, eb.exec.fcb_2, 16);
  p->ps_environ = env + 1;
  ((mcb *)MK_FP(env, 0))->m_psp = block + 1;
  ((mcb *)MK_FP(block, 0))->m_psp = block + 1;
  name_mcb(MK_FP(block, 0), name);

  cu_psp = block + 1;
  dta = &p->ps_cmd;
  InDOS = 0;
  depth++;
  user_run(start - im.low + im.entry, end, p);
  depth--;

  /* return_user has cleaned up; back to the state of the parent */
  cu_psp = parent;
  dta = old_dta;
  user_r = old_user_r;
  Int21AX = old_ax;
  InDOS = old_indos;
  return SUCCESS;
}

/* the current program ends: return_code and term_type are set */
VOID return_user(void)
{
  psp *p = MK_FP(cu_psp, 0);
  int i;

  setvec(0x22, p->ps_isv22);
  setvec(0x23, p->ps_isv23);
  setvec(0x24, p->ps_isv24);
  if (term_type != 3)
  {
    for (i = 0; i < p->ps_maxfiles; i++)
      DosClose(i);
    FcbCloseAll();
    FreeProcessMem(cu_psp);
  }
  flush();
  term_type = 0;
  break_flg = FALSE;
  program_ended();
  user_exit();
}

/* ^C: ask the handler of the program, if there is one, else end the program */
void spawn_int23(void)
{
  if (getvec(0x23))
    break_handler(getvec(0x23));
  term_type = 1;
  return_code = 0x100;
  return_user();
}

/* the program crashed, or used an INT that does not exist */
void dos_abort(void)
{
  term_type = 2;
  return_code = 0x2ff;
  return_user();
  __builtin_unreachable();
}

long dos_run(const char *name, const char *tail, const char *env)
{
  static char envbuf[256] __attribute__((aligned(16)));
  CommandTail ct;
  exec_blk eb;
  int n = strlen(tail);
  char *d = envbuf;
  COUNT rc;

  for (; *env; env += strlen(env) + 1, d += strlen(d) + 1)
    strcpy(d, env);
  *d = 0;
  memset(&eb, 0, sizeof(eb));
  memset(&ct, 0, sizeof(ct));
  ct.ctCount = n;
  memcpy(ct.ctBuffer, tail, n);
  ct.ctBuffer[n] = '\r';
  eb.exec.env_seg = FP_SEG(envbuf);
  eb.exec.cmd_line = &ct;
  rc = DosExec(0, &eb, (BYTE *)name);
  return rc < 0 ? rc : return_code;
}
