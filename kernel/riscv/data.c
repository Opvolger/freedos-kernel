/* The DOS data area (kernel.asm on x86). The order and offsets of these variables
   are not kept: with 64-bit pointers they can't be compatible with x86 anyway. */

#include "portab.h"
#include "globals.h"
#include "nls.h"

/* these have an unnamed struct type in globals.h */
asm(".comm _PriPathBuffer,128,16");
asm(".comm _SecPathBuffer,128,16");
asm(".comm FcbSearchBuffer,32,16");

UWORD NetBios;
BYTE net_name[16] = "               ";
BYTE net_set_count = 1;
BYTE NetDelay = 1, NetRetry = 3;

PARA uppermem_root = PARA_NONE;
UBYTE uppermem_link;
char *inputptr;
/* INT 21h/52h returns the address of DPBp; the first MCB is just before that, as on x86 */
struct { ULONG pad; PARA first_mcb; struct dpb *dpb; } list_of_lists
  __attribute__((aligned(8))) = { 0, 0, (struct dpb *)-1 };
asm(".globl first_mcb, DPBp\n"
    ".set first_mcb, list_of_lists + 4\n"
    ".set DPBp, list_of_lists + 8");
sfttbl *sfthead;
struct dhdr *clock, *syscon;
WORD maxsecsize = 512;
struct buffer *firstbuf;
unsigned char bufloc = LOC_CONV;
void *deblock_buf;
struct cds *CDSp, *current_ldt;
LONG current_filepos;
sfttbl *FCBp;
WORD nprotfcb;
UBYTE nblkdev, lastdrive, PrinterEcho;
UWORD LoL_nbuffers;
UBYTE mem_access_mode;
BYTE ErrorMode, InDOS, OpenMode, SAttr, dosidle_flag, Server_Call;
BYTE CritErrLocus, CritErrAction, CritErrClass, VgaSet, njoined;
VOID *setverPtr;
UWORD Int21AX;
COUNT CritErrCode;
BYTE *CritErrDev;
struct dirent SearchDir, DirEntBuffer;
UWORD wAttr;
BYTE default_drive;
dmatch sda_tmp_dm, sda_tmp_dm_ren;
BYTE term_type, abort_progress, break_flg, break_ena = 1;
void *dta;
seg cu_psp;
iregs *user_r;
fcb *sda_lpFcb;
sft *lpCurSft;
WORD current_sft_idx;
BYTE verify_ena, switchar = '/';
UWORD return_code;
UBYTE BootDrive = 1, CPULevel, scr_pos;
keyboard kb_buf = { 128 };
char local_buffer[LINEBUFSIZE0A];
UBYTE DiskTransferBuffer[MAX_SEC_SIZE];
struct cds TempCDS;
struct ClockRecord ClkRecord;
request CharReqHdr, IoReqHdr, MediaReqHdr;
/* the clock driver is called through BinaryCharIO, so this is the same request */
extern request ClkReqHdr __attribute__((alias("CharReqHdr")));
BYTE internal_data[1], swap_always[1], swap_indos[1];   /* no SDA to swap */
UWORD ext_open_action, ext_open_attrib, ext_open_mode;
BYTE os_setver_major = MAJOR_RELEASE, os_setver_minor = MINOR_RELEASE;
BYTE os_major = MAJOR_RELEASE, os_minor = MINOR_RELEASE;
BYTE rev_number, version_flags;
UBYTE bios_break_flag;
