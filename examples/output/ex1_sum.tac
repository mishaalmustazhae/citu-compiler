# CITU-TAC v1 input=examples/output/ex1_sum.atree
# IDX	OP	ARG1	ARG2	RESULT
# line 4: int32 jama(int32 n)
0	FUNC	jama	1	-
# line 8: i meindalo 1;
1	ASSIGN	1	-	i
# line 9: total meindalo 0;
2	ASSIGN	0	-	total
# line 10: jabtak (i < n + 1)
3	LABEL	-	-	L1
4	ADD	n	1	t1
5	IFGE	i	t1	L2
# line 12: total meindalo total + i;
6	ADD	total	i	t2
7	ASSIGN	t2	-	total
# line 13: i meindalo i + 1;
8	ADD	i	1	t3
9	ASSIGN	t3	-	i
10	GOTO	-	-	L1
11	LABEL	-	-	L2
# line 15: wapis total;
12	RET	total	-	-
13	ENDFUNC	jama	-	-
# line 18: int32 main()
14	FUNC	main	0	-
# line 21: result meindalo jama(10);
15	PARAM	10	-	-
16	CALL	jama	1	t4
17	ASSIGN	t4	-	result
# line 22: wapis 0;
18	RET	0	-	-
19	ENDFUNC	main	-	-
# END quads=20 temps=4 labels=2
