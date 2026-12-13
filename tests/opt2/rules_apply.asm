; opt2 test: every rule fires once
f_t:
    mov rax, rax
    add rcx, 0
    sub rax, 0
    mov [rbp-24], rax
    mov rax, [rbp-24]
    mov rcx, 7
    add rax, rcx
    mov rcx, -3
    cmp rax, rcx
    jge .L1
    jmp .L1
.L1:
    leave
    ret
