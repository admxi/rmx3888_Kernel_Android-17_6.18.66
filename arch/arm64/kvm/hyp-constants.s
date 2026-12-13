	.text
	.section	.note.gnu.property,"a",@note
	.p2align	3, 0x0
	.word	4
	.word	16
	.word	5
	.asciz	"GNU"
	.word	3221225472
	.word	4
	.word	3
	.word	0
.Lsec_end0:
	.text
	.file	"hyp-constants.c"
	.globl	main                            // -- Begin function main
	.p2align	2
	.type	main,@function
	.word	917620134                       // 0x36b1c5a6
main:                                   // @main
	.cfi_startproc
// %bb.0:
	hint	#34
	//APP

	.ascii	"->STRUCT_HYP_PAGE_SIZE 8 sizeof(struct hyp_page)"
	//NO_APP
	mov	w0, wzr
	ret
.Lfunc_end0:
	.size	main, .Lfunc_end0-main
	.cfi_endproc
                                        // -- End function
	.ident	"Ubuntu clang version 18.1.3 (1ubuntu1)"
	.section	".note.GNU-stack","",@progbits
	.addrsig
