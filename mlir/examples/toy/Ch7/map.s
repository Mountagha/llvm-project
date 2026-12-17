	.att_syntax
	.file	"LLVMDialectModule"
	.section	.rodata.cst32,"aM",@progbits,32
	.p2align	5, 0x0                          # -- Begin function map_64
	.type	.LCPI0_0,@object
.LCPI0_0:
	.quad	64                              # 0x40
	.quad	64                              # 0x40
	.quad	64                              # 0x40
	.quad	1                               # 0x1
	.size	.LCPI0_0, 32
	.text
	.globl	map_64
	# .prefalign	4, .Lfunc_end0, nop
	.type	map_64,@function
map_64:                                 # @map_64
# %bb.0:
	pushq	%r14
	pushq	%rbx
	pushq	%rax
	movq	%rdx, %r14
	movq	%rdi, %rbx
	movl	$32832, %edi                    # imm = 0x8040
	callq	malloc@PLT
	movq	%rax, %rcx
	addq	$63, %rax
	andq	$-64, %rax
	movq	$-2, %rdx
	movl	$992, %esi                      # imm = 0x3E0
	.p2align	4
.LBB0_1:                                # %.preheader
                                        # =>This Inner Loop Header: Depth=1
	vmovupd	-992(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -992(%rax,%rsi)
	vmovupd	-960(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -960(%rax,%rsi)
	vmovupd	-480(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -480(%rax,%rsi)
	vmovupd	-448(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -448(%rax,%rsi)
	vmovupd	-928(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -928(%rax,%rsi)
	vmovupd	-896(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -896(%rax,%rsi)
	vmovupd	-416(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -416(%rax,%rsi)
	vmovupd	-384(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -384(%rax,%rsi)
	vmovupd	-864(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -864(%rax,%rsi)
	vmovupd	-832(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -832(%rax,%rsi)
	vmovupd	-352(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -352(%rax,%rsi)
	vmovupd	-320(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -320(%rax,%rsi)
	vmovupd	-800(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -800(%rax,%rsi)
	vmovupd	-768(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -768(%rax,%rsi)
	vmovupd	-288(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -288(%rax,%rsi)
	vmovupd	-256(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -256(%rax,%rsi)
	vmovupd	-736(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -736(%rax,%rsi)
	vmovupd	-704(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -704(%rax,%rsi)
	vmovupd	-224(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -224(%rax,%rsi)
	vmovupd	-192(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -192(%rax,%rsi)
	vmovupd	-672(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -672(%rax,%rsi)
	vmovupd	-640(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -640(%rax,%rsi)
	vmovupd	-160(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -160(%rax,%rsi)
	vmovupd	-128(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -128(%rax,%rsi)
	vmovupd	-608(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -608(%rax,%rsi)
	vmovupd	-576(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -576(%rax,%rsi)
	vmovupd	-96(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -96(%rax,%rsi)
	vmovupd	-64(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -64(%rax,%rsi)
	vmovupd	-544(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -544(%rax,%rsi)
	vmovupd	-512(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -512(%rax,%rsi)
	vmovupd	-32(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, -32(%rax,%rsi)
	vmovupd	(%r14,%rsi), %ymm0
	vaddpd	%ymm0, %ymm0, %ymm0
	vmovapd	%ymm0, (%rax,%rsi)
	addq	$2, %rdx
	addq	$1024, %rsi                     # imm = 0x400
	cmpq	$62, %rdx
	jb	.LBB0_1
# %bb.2:
	vmovaps	.LCPI0_0(%rip), %ymm0           # ymm0 = [64,64,64,1]
	vmovups	%ymm0, 24(%rbx)
	movq	%rax, 8(%rbx)
	movq	%rcx, (%rbx)
	movq	$0, 16(%rbx)
	movq	%rbx, %rax
	addq	$8, %rsp
	popq	%rbx
	popq	%r14
	vzeroupper
	retq
.Lfunc_end0:
	.size	map_64, .Lfunc_end0-map_64
                                        # -- End function
	.section	".note.GNU-stack","",@progbits
