# Before the game writes to a place the first time in a frame (rewind.cpp), what is there is put by: 128 bytes. r2 = a place in them.
# It changes r2 and nothing else of the game's.
.set CTX, 0x7300
.set KEEP, CTX + 0x900          # three registers and the conditions
.set NEXT, CTX + 0x920          # where the next 128 bytes go
.set LIST, CTX + 0x924          # and where they are from
.set LAST, CTX + 0x928          # the end of the room for the list
note:
    std r3, KEEP(r13)
    std r4, KEEP+8(r13)
    std r5, KEEP+16(r13)
    mfcr r5
    std r5, KEEP+24(r13)
    rlwinm r3, r2, 0, 0, 24
    lwz r5, LIST(r13)
    lwz r4, LAST(r13)
    cmplw cr7, r5, r4
    bge- cr7, 1f                # no more room: rewind.cpp sees that the list is full
    rlwinm r4, r2, 25, 7, 31
    oris r4, r4, 0x8C00
    li r2, 1
    stb r2, 0(r4)
    stw r3, 0(r5)
    addi r5, r5, 4
    stw r5, LIST(r13)
    lwz r4, NEXT(r13)
    addi r5, r4, 128
    stw r5, NEXT(r13)
    dcbz 0, r4
    li r2, 16
    lvx v0, 0, r3
    li r5, 32
    lvx v1, r3, r2
    lvx v2, r3, r5
    stvx v0, 0, r4
    stvx v1, r4, r2
    stvx v2, r4, r5
    li r2, 48
    li r5, 64
    lvx v0, r3, r2
    lvx v1, r3, r5
    stvx v0, r4, r2
    stvx v1, r4, r5
    li r2, 80
    li r5, 96
    lvx v0, r3, r2
    lvx v1, r3, r5
    stvx v0, r4, r2
    stvx v1, r4, r5
    li r2, 112
    lvx v0, r3, r2
    stvx v0, r4, r2
1:  ld r5, KEEP+24(r13)
    mtcrf 1, r5
    ld r3, KEEP(r13)
    ld r4, KEEP+8(r13)
    ld r5, KEEP+16(r13)
    blr
note_end:
