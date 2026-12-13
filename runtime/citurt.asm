; citurt.asm - the Citu runtime
;
; Every Citu program is linked with this object. The operating system starts
; a program at _start (not at main), so _start:
;   1. clears rbp, marking the outermost stack frame for debuggers,
;   2. aligns rsp to 16 bytes, as the System V ABI requires at a call,
;   3. calls the program's main (named f_main by the code generator),
;   4. exits through the Linux exit system call (number 60) with main's
;      return value as the exit status, so `echo $?` shows it (mod 256).
default rel
section .text
global _start
extern f_main

_start:
    xor rbp, rbp
    and rsp, -16
    call f_main
    mov edi, eax            ; exit status = main's return value
    mov eax, 60             ; sys_exit
    syscall
