.syntax unified
.arm
.text
.balign 4
.hidden hk_arm_slots
.global hk_arm_slots
.type hk_arm_slots,%object
hk_arm_slots:
.set hook_id, 0
.rept 2048
    movw ip, #hook_id
    b hk_arm_entry
    .set hook_id, hook_id + 1
.endr
.size hk_arm_slots, .-hk_arm_slots

.hidden hk_arm_entry
.type hk_arm_entry,%function
hk_arm_entry:
    .fnstart
    .save {r4, lr}
    push {r4, lr}
    .pad #408
    sub sp, sp, #408
    /* 0..47 outgoing stack; 48..63 incoming registers; 64..71 result;
       72..407 canonical HkRegs kept at the same address for pre and post. */
    add r4, sp, #48
    stmia r4, {r0-r3}
    mov r0, ip
    mov r1, r4
    add r2, sp, #416
    mov r3, sp
    bl hk_arm_pre
    cmp r0, #0
    beq 1f
    mov ip, r0
    ldr r1, [r4, #16]
    cmp r1, #0
    bne 2f
    ldmia r4, {r0-r3}
    blx ip
    str r0, [r4, #16]
    str r1, [r4, #20]
    mov r0, r4
    bl hk_arm_post
1:
    ldr r0, [r4, #16]
    ldr r1, [r4, #20]
    add sp, sp, #408
    pop {r4, pc}
2:
    /* Restore the caller's untouched stack, including stack arguments. */
    ldmia r4, {r0-r3}
    add sp, sp, #408
    pop {r4, lr}
    bx ip
    .fnend
.size hk_arm_entry, .-hk_arm_entry
.section .note.GNU-stack,"",%progbits
