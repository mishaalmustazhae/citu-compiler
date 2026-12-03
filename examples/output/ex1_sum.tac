# CITU-TAC v1 input=examples/output/ex1_sum.atree
# IDX	OP	ARG1	ARG2	RESULT
0	FUNC	jama	1	-
1	ASSIGN	1	-	i
2	ASSIGN	0	-	total
3	LABEL	-	-	L1
4	ADD	n	1	t1
5	IFGE	i	t1	L2
6	ADD	total	i	t2
7	ASSIGN	t2	-	total
8	ADD	i	1	t3
9	ASSIGN	t3	-	i
10	GOTO	-	-	L1
11	LABEL	-	-	L2
12	RET	total	-	-
13	ENDFUNC	jama	-	-
14	FUNC	main	0	-
15	PARAM	10	-	-
16	CALL	jama	1	t4
17	ASSIGN	t4	-	result
18	RET	0	-	-
19	ENDFUNC	main	-	-
# END quads=20 temps=4 labels=2
