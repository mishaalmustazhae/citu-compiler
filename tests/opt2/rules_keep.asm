; opt2 test: look-alikes that must NOT change
f_t:
    mov rax, rcx
    mov [rbp-8], rax
    add rax, 1
    mov dword [rbp-8], eax
    movsxd rax, dword [rbp-8]
    mov [rbp-16], rax
.L2:
    mov rax, [rbp-16]
    mov [rbp-16], rax
    mov rax, [rbp-24]
    mov rcx, 5
    add rax, rcx
    mov rdx, rcx
    mov rcx, 5000000000
    add rax, rcx
    mov rcx, 4
    sub rax, rcx
    call f_t
    jmp .L3
.L2b:
    nop
.L3:
    ret
