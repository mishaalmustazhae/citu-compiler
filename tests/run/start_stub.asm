; test-only start code: calls main and exits with its value.
; Used by tests/run_tests.sh until the runtime and linker modules exist.
default rel
section .text
global _start
extern f_main
_start:
    and rsp, -16
    call f_main
    mov edi, eax
    mov eax, 60
    syscall
