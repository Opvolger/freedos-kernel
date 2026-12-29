/* Built-in device drivers: console, clock, NUL, AUX, PRN and block devices */

#include "portab.h"
#include "globals.h"
#include "riscv.h"

static int ahead = -1;          /* key that was read ahead */

static int key_ready(void)
{
  if (ahead < 0)
    ahead = con_poll();
  return ahead >= 0;
}

static WORD con_driver(rqptr rq)
{
  UBYTE *p;
  UWORD n;

  switch (rq->r_command)
  {
    case C_INPUT:
      for (p = (UBYTE *)rq->r_trans, n = rq->r_count; n--; p++)
      {
        *p = key_ready() ? ahead : con_getc();
        ahead = -1;
      }
      break;
    case C_NDREAD:
      if (!key_ready())
        return S_DONE | S_BUSY;
      rq->r_ndbyte = ahead;
      break;
    case C_ISTAT:
      return key_ready() ? S_DONE : S_DONE | S_BUSY;
    case C_IFLUSH:
      while (key_ready())
        ahead = -1;
      break;
    case C_OUTPUT:
    case C_OUTVFY:
      for (p = (UBYTE *)rq->r_trans, n = rq->r_count; n--; p++)
        con_putc(*p);
      break;
    case C_OSTAT:
    case C_OFLUSH:
    case C_OPEN:
    case C_CLOSE:
      break;
    default:
      return S_ERROR | S_DONE | E_CMD;
  }
  return S_DONE;
}

/* NUL; also AUX and PRN, as there is no second serial port or printer.
   Never busy: a read returns at once, with 0 bytes */
static WORD nul_driver(rqptr rq)
{
  if (rq->r_command == C_INPUT)
    rq->r_count = 0;
  return S_DONE;
}

ULONG ReadPCClock(void)
{
  extern UWORD DaysSinceEpoch;
  static unsigned seen;

  DaysSinceEpoch += bios_days - seen;
  seen = bios_days;
  return bios_ticks;
}

VOID WritePCClock(ULONG ticks) { bios_ticks = ticks; }
VOID WriteATClock(BYTE *days, BYTE hours, BYTE minutes, BYTE seconds) { }

COUNT blk_driver(rqptr rq)
{
  static bpb disk_bpb;
  ULONG lba;

  switch (rq->r_command)
  {
    case C_MEDIACHK:
      rq->r_mcretcode = M_NOT_CHANGED;
      return S_DONE;
    case C_BLDBPB:
      if (disk_rw(rq->r_unit, 0, 0, rq->r_bpfat, 1))
        return S_ERROR | S_DONE | E_READ;
      memcpy(&disk_bpb, &rq->r_bpfat->bt_bpb, sizeof(bpb));
      if (disk_bpb.bpb_nbyte != 512 || disk_bpb.bpb_nsector == 0
          || disk_bpb.bpb_nfat == 0)
        return S_ERROR | S_DONE | E_MEDIA;
      rq->r_bpptr = &disk_bpb;
      return S_DONE;
    case C_INPUT:
    case C_OUTPUT:
    case C_OUTVFY:
      lba = rq->r_start == HUGECOUNT ? (ULONG)rq->r_huge : rq->r_start;
      if (disk_rw(rq->r_unit, rq->r_command != C_INPUT, lba, rq->r_trans, rq->r_count))
        return S_ERROR | S_DONE | (rq->r_command == C_INPUT ? E_READ : E_WRITE);
      return S_DONE;
    case C_REMMEDIA:
      return S_DONE | S_BUSY;   /* fixed */
    default:
      return S_ERROR | S_DONE | E_CMD;
  }
}

/* only for INT 21h/7302h "rebuild DPB": the BPB is always read from the disk here */
ddt *getddt(int dev)
{
  static ddt unused;

  return &unused;
}

extern WORD clk_driver(rqptr);
#define DRV(f) (VOID (*)(void))(f), (VOID (*)(void))(f)

struct dhdr blk_dev = { (struct dhdr *)-1, ATTR_HUGE | ATTR_EXCALLS, DRV(blk_driver), { 0 } };
struct dhdr clk_dev = { &blk_dev, ATTR_CHAR | ATTR_CLOCK, DRV(clk_driver), "CLOCK$  " };
struct dhdr prn_dev = { &clk_dev, ATTR_CHAR, DRV(nul_driver), "PRN     " };
struct dhdr aux_dev = { &prn_dev, ATTR_CHAR, DRV(nul_driver), "AUX     " };
struct dhdr con_dev = { &aux_dev, ATTR_CHAR | ATTR_FASTCON | ATTR_CONOUT | ATTR_CONIN,
                        DRV(con_driver), "CON     " };
struct dhdr nul_dev = { &con_dev, ATTR_CHAR | ATTR_NULL, DRV(nul_driver), "NUL     " };
