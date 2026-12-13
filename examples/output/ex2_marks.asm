; CITU-ASM v1 input=examples/output/ex2_marks.otac
default rel
section .text

global f_bharo
f_bharo:
    push rbp
    mov rbp, rsp
    mov rax, 45
    mov rcx, 0
    lea rdx, [rel g_marks]
    mov word [rdx+rcx*2], ax
    mov rax, 72
    mov rcx, 1
    lea rdx, [rel g_marks]
    mov word [rdx+rcx*2], ax
    mov rax, 38
    mov rcx, 2
    lea rdx, [rel g_marks]
    mov word [rdx+rcx*2], ax
    mov rax, 91
    mov rcx, 3
    lea rdx, [rel g_marks]
    mov word [rdx+rcx*2], ax
    mov rax, 60
    mov rcx, 4
    lea rdx, [rel g_marks]
    mov word [rdx+rcx*2], ax
    jmp .ret_bharo
.ret_bharo:
    leave
    ret

global f_main
f_main:
    push rbp
    mov rbp, rsp
    sub rsp, 32
    call f_bharo
    mov rcx, 0
    lea rdx, [rel g_marks]
    movsx rax, word [rdx+rcx*2]
    mov word [rbp-6], ax
    mov rax, 0
    mov word [rbp-4], ax
    mov rax, 0
    mov word [rbp-2], ax
    mov rax, 0
    mov word [rbp-8], ax
.L1:
    movsx rax, word [rbp-8]
    mov rcx, 5
    cmp rax, rcx
    jge .L2
    movsx rcx, word [rbp-8]
    lea rdx, [rel g_marks]
    movsx rax, word [rdx+rcx*2]
    mov [rbp-16], rax
    mov rax, [rbp-16]
    movsx rcx, word [rbp-6]
    cmp rax, rcx
    jle .L3
    movsx rcx, word [rbp-8]
    lea rdx, [rel g_marks]
    movsx rax, word [rdx+rcx*2]
    mov word [rbp-6], ax
.L3:
    movsx rcx, word [rbp-8]
    lea rdx, [rel g_marks]
    movsx rax, word [rdx+rcx*2]
    mov [rbp-24], rax
    mov rax, [rbp-24]
    mov rcx, 49
    cmp rax, rcx
    jle .L4
    movsx rax, word [rbp-4]
    mov rcx, 1
    add rax, rcx
    mov word [rbp-4], ax
    jmp .L5
.L4:
    movsx rax, word [rbp-2]
    mov rcx, 1
    add rax, rcx
    mov word [rbp-2], ax
.L5:
    movsx rax, word [rbp-8]
    mov rcx, 1
    add rax, rcx
    mov word [rbp-8], ax
    jmp .L1
.L2:
    movsx rax, word [rbp-6]
    jmp .ret_main
.ret_main:
    leave
    ret

section .bss
    alignb 8
g_marks:  resb 10        ; int16[5]
; END lines=82 errors=0
