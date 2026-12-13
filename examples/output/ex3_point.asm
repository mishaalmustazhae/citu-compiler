; CITU-ASM v1 input=examples/output/ex3_point.otac
default rel
section .text

global f_farq
f_farq:
    push rbp
    mov rbp, rsp
    sub rsp, 32
    mov rax, rdi
    mov dword [rbp-8], eax
    mov rax, rsi
    mov dword [rbp-4], eax
    movsxd rax, dword [rbp-8]
    movsxd rcx, dword [rbp-4]
    cmp rax, rcx
    jle .L1
    movsxd rax, dword [rbp-8]
    movsxd rcx, dword [rbp-4]
    sub rax, rcx
    mov [rbp-16], rax
    mov rax, [rbp-16]
    jmp .ret_farq
.L1:
    movsxd rax, dword [rbp-4]
    movsxd rcx, dword [rbp-8]
    sub rax, rcx
    mov [rbp-24], rax
    mov rax, [rbp-24]
    jmp .ret_farq
.ret_farq:
    leave
    ret

global f_main
f_main:
    push rbp
    mov rbp, rsp
    sub rsp, 80
    mov rax, 3
    mov dword [rbp-24+0], eax
    mov rax, 7
    mov dword [rbp-24+4], eax
    mov rax, 0
    mov dword [rbp-8], eax
.L3:
    movsxd rax, dword [rbp-24+0]
    mov [rbp-32], rax
    mov rax, [rbp-32]
    mov rcx, 1
    add rax, rcx
    mov [rbp-40], rax
    mov rax, [rbp-40]
    mov dword [rbp-24+0], eax
    movsxd rax, dword [rbp-8]
    mov rcx, 1
    add rax, rcx
    mov dword [rbp-8], eax
    movsxd rax, dword [rbp-24+4]
    mov [rbp-48], rax
    mov rax, [rbp-40]
    mov rcx, [rbp-48]
    cmp rax, rcx
    jne .L3
    movsxd rax, dword [rbp-24+0]
    mov [rbp-56], rax
    movsxd rax, dword [rel g_origin+4]
    mov [rbp-64], rax
    mov rax, [rbp-56]
    mov rdi, rax
    mov rax, [rbp-64]
    mov rsi, rax
    call f_farq
    mov [rbp-72], rax
    mov rax, [rbp-72]
    movsxd rcx, dword [rbp-8]
    add rax, rcx
    mov [rbp-80], rax
    mov rax, [rbp-80]
    jmp .ret_main
.ret_main:
    leave
    ret

section .bss
    alignb 8
g_origin:  resb 8        ; struct Point
; END lines=71 errors=0
