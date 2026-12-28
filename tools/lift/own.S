# The game's lengths and square roots as a PS3 does them best. The Wii takes a quick guess at 1 / root and betters it; the
# PS3's guess is a worse one, and a root and a division instead cost 160 steps. tools/lift/own.sh makes own.inc of this.
# r3, r4: places of three floats; f1 gives back. r13 + 29752 holds 1.0 (lift.h: ctx::ONE).
	.machine "cell"
length:			# 801ED04C: the length of (r3)
	clrldi	3, 3, 32
	lfs	0, 0(3)
	lfs	1, 8(3)
	lfs	2, 4(3)
	fmuls	0, 0, 0
	fmuls	2, 2, 2
	fmadds	1, 1, 1, 0
	fadds	1, 1, 2
	fsqrts	1, 1
	blr
root:			# 8003DB08: of f1, and 0 when it is not above 0
	fsubs	0, 1, 1
	fneg	3, 1
	fsqrts	2, 1
	fsel	1, 3, 0, 2
	blr
turned_root:		# 8003DB58: 1 / root of f1, and 0 when it is below 0.00000012 (which lies at 805A1704)
	lis	11, 0x805A
	clrldi	11, 11, 32
	lfs	0, 0x1704(11)
	fsubs	3, 1, 0
	fsqrts	2, 1
	lfs	0, 29752(13)
	fsubs	1, 0, 0
	fdivs	2, 0, 2
	fsel	1, 3, 2, 1
	blr
direction:		# 801ED008: (r3) made as long as 1, to (r4)
	clrldi	3, 3, 32
	clrldi	4, 4, 32
	li	5, 16
	li	6, 4
	lvlx	0, 0, 3
	lvrx	1, 5, 3
	vspltisw 2, -1
	vor	0, 0, 1
	vslw	2, 2, 2		# -0
	vspltisw 3, 1
	vmaddfp	4, 0, 0, 2	# squares
	vcfsx	10, 3, 0	# 1
	vcfsx	11, 3, 1	# 1/2
	li	7, 8
	vsldoi	5, 4, 4, 4
	vsldoi	6, 4, 4, 8
	lvsr	12, 0, 4
	vaddfp	5, 5, 4
	vaddfp	5, 5, 6		# their sum
	vrsqrtefp 7, 5
	vmaddfp	8, 7, 5, 2	# n g
	vmaddfp	9, 7, 11, 2	# g / 2
	vnmsubfp 8, 8, 7, 10	# 1 - n g g
	vmaddfp	7, 8, 9, 7
	vspltw	7, 7, 0
	vmaddfp	0, 0, 7, 2
	vperm	0, 0, 0, 12
	stvewx	0, 0, 4
	stvewx	0, 6, 4
	stvewx	0, 7, 4
	blr
end:
