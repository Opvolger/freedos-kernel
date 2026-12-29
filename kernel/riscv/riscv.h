/* Interface between the FreeDOS core and the RISC-V platform code.
   Only simple types: the core is built with packed structures. */
#ifndef FREEDOS_RISCV_H
#define FREEDOS_RISCV_H

/* registers of an INT, in this order; the same layout as iregs in pcb.h */
enum { R_AX, R_BX, R_CX, R_DX, R_SI, R_DI, R_BP, R_DS, R_ES, R_IP, R_CS,
       R_FLAGS, R_COUNT };

/* ---- provided by the platform ---- */
void con_putc(int c);
int con_peek(void);             /* next byte from the keyboard, -1 if there is none */
int con_getc(void);             /* wait for a byte; keys like F1 are 0 and a scan code */
/* INT 23h: call the handler of the running program. It returns only when the program must end;
   otherwise the platform starts the INT 21h call again */
void break_handler(void *handler);
extern volatile unsigned int bios_ticks;        /* 18.2 Hz, since midnight */
extern volatile unsigned int bios_days;         /* number of midnights passed */
/* run a program in U-mode, until user_exit(); can be nested */
void user_run(unsigned long entry, unsigned long sp, void *psp);
_Noreturn void user_exit(void);
/* a program has ended, also after a crash */
void program_ended(void);
/* transfer sectors of 512 bytes; drive 0 = A:. Returns 0 if ok */
int disk_rw(int drive, int write, unsigned int lba, void *buf, unsigned int count);

/* ---- provided by FreeDOS ---- */
/* memory for programs; the drives (bit 0 = A:); time as from the clock */
void dos_init(void *mem_start, void *mem_end, unsigned int drives);
void dos_set_clock(int year, int month, int day, int hour, int min, int sec);
void dos_int21(unsigned long *regs);
_Noreturn void dos_abort(void); /* the running program crashed: end it */
/* start the first program; env: strings, then an empty string.
   Returns the exit code (high byte: how it ended) or a negative error */
long dos_run(const char *name, const char *tail, const char *env);

#endif
