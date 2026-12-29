/* Start-up: what main.c and config.c do on x86, with fixed table sizes */

#include "portab.h"
#include "globals.h"
#include "riscv.h"

#define NBUFFERS 64
#define NFILES 64
#define LASTDRIVE 26

static struct buffer buffers[NBUFFERS];
static struct cds cds_table[LASTDRIVE];
static struct dpb dpbs[8];
static sfttbl files;
static psp psp0 __attribute__((aligned(16)));

static void init_buffers(void)
{
  int i;

  for (i = 0; i < NBUFFERS; i++)
  {
    buffers[i].b_next = (size_t)&buffers[(i + 1) % NBUFFERS];
    buffers[i].b_prev = (size_t)&buffers[(i + NBUFFERS - 1) % NBUFFERS];
  }
  firstbuf = buffers;
  LoL_nbuffers = NBUFFERS;
}

static void init_drives(int units)
{
  int i;

  if (units > (int)LENGTH(dpbs))
    units = LENGTH(dpbs);
  blk_dev.dh_name[0] = nblkdev = units;
  for (i = 0; i < units; i++)
  {
    dpbs[i].dpb_next = i + 1 < units ? &dpbs[i + 1] : (struct dpb *)-1;
    dpbs[i].dpb_unit = dpbs[i].dpb_subunit = i;
    dpbs[i].dpb_device = &blk_dev;
    dpbs[i].dpb_flags = M_CHANGED;
  }
  if (units)
    DPBp = dpbs;

  lastdrive = LASTDRIVE;
  CDSp = cds_table;
  for (i = 0; i < LASTDRIVE; i++)
  {
    struct cds *c = &cds_table[i];

    strcpy(c->cdsCurrentPath, "A:\\");
    c->cdsCurrentPath[0] += i;
    if (i < units)
    {
      c->cdsDpb = &dpbs[i];
      c->cdsFlags = CDSPHYSDRV;
    }
    c->cdsStrtClst = 0xffff;
    c->cdsParam = 0xffff;
    c->cdsUserData = 0xffff;
    c->cdsBackslashOffset = 2;
  }
}

static void init_psp(void)
{
  psp0.ps_parent = cu_psp = FP_SEG(&psp0);
  psp0.ps_maxfiles = sizeof(psp0.ps_files);
  psp0.ps_filetab = psp0.ps_files;
  memset(psp0.ps_files, 0xff, sizeof(psp0.ps_files));
  psp0.ps_prevpsp = (VOID *)-1;
  psp0.ps_retdosver = os_setver_minor << 8 | os_setver_major;
  psp0.ps_cmd.ctBuffer[0] = '\r';
  dta = &psp0.ps_cmd;
}

void dos_init(void *mem_start, void *mem_end, int units)
{
  mcb *m;

  first_mcb = FP_SEG((char *)mem_start + 15);
  m = MK_FP(first_mcb, 0);
  memset(m, 0, sizeof(*m));
  m->m_type = MCB_LAST;
  m->m_psp = FREE_PSP;
  m->m_size = FP_SEG(mem_end) - first_mcb - 1;

  sfthead = &files;
  files.sftt_next = (sfttbl *)-1;
  files.sftt_count = NFILES;
  clock = &clk_dev;
  syscon = &con_dev;
  init_buffers();
  init_drives(units);
  init_psp();

  /* handles 0-4: CON CON CON AUX PRN; 1 is opened as handle 0 first */
  if (DosOpen("CON", O_RDWR, 0) != 0 || DosForceDup(0, 1) || DosForceDup(0, 2)
      || DosOpen("AUX", O_RDWR, 0) != 3 || DosOpen("PRN", O_WRONLY, 0) != 4)
    panic("can't open the standard handles");
}

void dos_set_clock(int year, int month, int day, int hour, int min, int sec)
{
  struct dosdate dd = { year, day, month };
  struct dostime dt = { min, hour, 0, sec };

  DosSetDate(&dd);
  DosSetTime(&dt);
}
