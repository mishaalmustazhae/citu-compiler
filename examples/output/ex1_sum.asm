; CITU-ASM v1 input=examples/output/ex1_sum.otac
default rel
section .text

global f_jama
f_jama:
    push rbp
    mov rbp, rsp
    sub rsp, 32
    mov rax, rdi
    mov dword [rbp-16], eax
    mov rax, 1
    mov dword [rbp-12], eax
    mov rax, 0
    mov dword [rbp-8], eax
.L1:
    movsxd rax, dword [rbp-16]
    mov rcx, 1
    add rax, rcx
    mov [rbp-24], rax
    movsxd rax, dword [rbp-12]
    mov rcx, [rbp-24]
    cmp rax, rcx
    jge .L2
    movsxd rax, dword [rbp-8]
    movsxd rcx, dword [rbp-12]
    add rax, rcx
    mov dword [rbp-8], eax
    movsxd rax, dword [rbp-12]
    mov rcx, 1
    add rax, rcx
    mov dword [rbp-12], eax
    jmp .L1
.L2:
    movsxd rax, dword [rbp-8]
    jmp .ret_jama
.ret_jama:
    leave
    ret

global f_main
f_main:
    push rbp
    mov rbp, rsp
    sub rsp, 16
    mov rax, 10
    mov rdi, rax
    call f_jama
    mov rax, 0
    jmp .ret_main
.ret_main:
    leave
    ret
; END lines=40 errors=0
