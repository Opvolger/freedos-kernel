/* C replacements for the assembler support code: asmsupt.asm, entry.asm, execrh.asm,
   int2f.asm, procsupt.asm */

#include <stddef.h>
#include "portab.h"
#include "globals.h"
#include "riscv.h"

_Static_assert(sizeof(iregs) == R_COUNT * sizeof(unsigned long), "iregs");
_Static_assert(sizeof(mcb) == 16, "mcb");
_Static_assert(sizeof(struct dirent) == 32, "dirent");
_Static_assert(sizeof(dmatch) == 43 && offsetof(dmatch, dm_attr_fnd) == 21, "dta");
_Static_assert(sizeof(fcb) == 37, "fcb");
_Static_assert(sizeof(struct lfn_entry) == 32, "lfn");
_Static_assert(offsetof(boot, bt_bpb) == 11 && sizeof(bpb) == 41, "bpb");
_Static_assert(offsetof(psp, ps_fcb1) == 0x5c && offsetof(psp, ps_cmd) == 0x80
               && sizeof(psp) == 256, "psp");

void *memcpy(void *d, const void *s, size_t n)
{
  char *p = d;
  const char *q = s;

  if ((((size_t)p | (size_t)q) & 7) == 0)
    for (; n >= 8; n -= 8, p += 8, q += 8)
      *(unsigned long *)p = *(const unsigned long *)q;
  while (n--)
    *p++ = *q++;
  return d;
}

void *memset(void *d, int c, size_t n)
{
  char *p = d;

  while (n--)
    *p++ = c;
  return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
  const UBYTE *p = a, *q = b;

  for (; n--; p++, q++)
    if (*p != *q)
      return *p - *q;
  return 0;
}

void fmemcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void *fmemset(void *d, int c, size_t n) { return memset(d, c, n); }
int fmemcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }

void *fmemchr(const void *s, int c, size_t n)
{
  const UBYTE *p = s;

  for (; n--; p++)
    if (*p == (UBYTE)c)
      return (void *)p;
  return NULL;
}

char *strcpy(char *d, const char *s)
{
  char *r = d;

  while ((*d++ = *s++) != '\0')
    ;
  return r;
}

void fstrcpy(char *d, const char *s) { strcpy(d, s); }

char *fstrchr(const char *s, int c)
{
  for (; *s; s++)
    if (*s == (char)c)
      return (char *)s;
  return NULL;
}

void int29(int c) { con_putc(c); }

/* No INT 28h/2Fh yet, so no TSRs, redirector, SHARE or NLSFUNC */
void DosIdle_int(void) { }
void DosIdle_hlt(void) { }

long network_redirector_mx(unsigned cmd, void *s, void *arg)
{
  return DE_INVLDFUNC;
}

long call_nls(UWORD bp, VOID *buf, UWORD subfct, UWORD cp, UWORD cntry, UWORD size)
{
  return 0x1400;                /* not installed */
}

unsigned char share_check(void) { return 0; }
int share_open_check(const char *name, seg psp, int openmode, int sharemode) { return 0; }
void share_close_file(int fileno) { }
int share_access_check(seg psp, int fileno, unsigned long ofs, unsigned long len, int crit)
{
  return SUCCESS;
}
int share_lock_unlock(seg psp, int fileno, unsigned long ofs, unsigned long len, int unlock)
{
  return DE_INVLDFUNC;
}
int share_is_file_open(const char *name, unsigned short *mode, seg *psp) { return 0; }

UWORD call_intr(WORD nr, iregs *r)
{
  r->flags |= FLG_CARRY;
  return r->AX;
}

/* the strategy and interrupt routines of a driver are one function here */
WORD execrh(request *rq, struct dhdr *dev)
{
  rq->r_status = ((WORD (*)(rqptr))dev->dh_interrupt)(rq);
  return rq->r_status;
}

/* there is no INT 24h yet: report the error and fail the call */
COUNT CriticalError(COUNT nFlag, COUNT nDrive, COUNT nError, struct dhdr *dev)
{
  put_string("\nCritical error ");
  put_unsigned(nError, 10, 2);
  if (!(nFlag & EFLG_CHAR))
  {
    put_string(" on drive ");
    put_console('A' + nDrive);
  }
  put_string("\n");
  return FAIL;
}

/* INT vectors: only stored, nothing calls them yet */
static intvec vectors[256];
intvec getvec(unsigned char n) { return vectors[n]; }
void setvec(unsigned char n, intvec v) { vectors[n] = v; }

/* Processes: only what the built-in program needs, task.c comes later */
static void close_files(void)
{
  psp *p = MK_FP(cu_psp, 0);
  int i;

  for (i = 5; i < p->ps_maxfiles; i++)
    if (p->ps_filetab[i] != 0xff)
      DosClose(i);
  flush();
}

void dos_abort(void)
{
  close_files();
  InDOS = 0;
  break_flg = FALSE;
}

VOID return_user(void)
{
  term_type = 0;
  dos_abort();
  user_exit(return_code & 0xff);
}

void spawn_int23(void)
{
  return_code = 0x100;
  return_user();
}

ULONG SftGetFsize(int sft_idx)
{
  sft *s = idx_to_sft(sft_idx);

  return BAD_SFT(s) ? (ULONG)DE_INVLDHNDL : s->sft_size;
}

COUNT DosExec(COUNT mode, exec_blk *ep, BYTE *lp) { return DE_INVLDFUNC; }
VOID new_psp(seg para, seg cur) { }
VOID child_psp(seg para, seg cur, int size) { }

VOID int21_syscall(iregs *r);   /* inthndlr.c */
VOID int21_service(iregs *r);

/* INT 21h, see entry.asm: some functions do not count as "in DOS" */
void dos_int21(unsigned long *regs)
{
  iregs *r = (iregs *)regs;

  switch (r->AH)
  {
    case 0x25:
      setvec(r->AL, (intvec)MK_FP(r->DS, r->DX));
      return;
    case 0x35:
      r->ES = FP_SEG(getvec(r->AL));
      r->BX = FP_OFF(getvec(r->AL));
      return;
    case 0x33:
    case 0x50:
    case 0x51:
    case 0x62:
      int21_syscall(r);
      return;
  }
  InDOS++;
  user_r = r;
  Int21AX = r->AX;
  int21_service(r);
  InDOS--;
}
