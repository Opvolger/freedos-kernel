/* Interface between the FreeDOS core and the RISC-V platform code.
   Only simple types: the core is built with packed structures. */
#ifndef FREEDOS_RISCV_H
#define FREEDOS_RISCV_H

/* registers of an INT, in this order; the same layout as iregs in pcb.h */
enum { R_AX, R_BX, R_CX, R_DX, R_SI, R_DI, R_BP, R_DS, R_ES, R_IP, R_CS,
       R_FLAGS, R_COUNT };

/* ---- provided by the platform ---- */
void con_putc(int c);
int con_poll(void);             /* next key, -1 if there is none */
int con_getc(void);             /* wait for a key */
extern volatile unsigned int bios_ticks;        /* 18.2 Hz, since midnight */
extern volatile unsigned int bios_days;         /* number of midnights passed */
_Noreturn void user_exit(long code);    /* end the running program */
/* transfer sectors of 512 bytes; returns 0 if ok */
int disk_rw(int unit, int write, unsigned int lba, void *buf, unsigned int count);

/* ---- provided by FreeDOS ---- */
/* memory for programs; number of disk units; time as from the clock */
void dos_init(void *mem_start, void *mem_end, int units);
void dos_set_clock(int year, int month, int day, int hour, int min, int sec);
void dos_int21(unsigned long *regs);
void dos_abort(void);           /* a program crashed: clean up its state */

#endif
