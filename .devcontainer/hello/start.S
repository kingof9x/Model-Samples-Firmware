/* Entry: point the stack at the top of RAM, call hello(buffer), stop on an illegal opcode. */
    .text
    .globl _start
_start:
    move.l  #0x00100000, %sp
    pea     0x00080000
    jsr     hello
    addq.l  #4, %sp
    .short  0x4afc          /* ILLEGAL: the emulator stops here with the result in d0 */
