# CITU-TAC v1 input=examples/output/ex3_point.atree
# IDX	OP	ARG1	ARG2	RESULT
0	GLOBAL	origin	struct Point	-
# line 12: int32 farq(int32 a, int32 b)
1	FUNC	farq	2	-
# line 14: agar (a > b)
2	IFLE	a	b	L1
# line 16: wapis a - b;
3	SUB	a	b	t1
4	RET	t1	-	-
5	GOTO	-	-	L2
6	LABEL	-	-	L1
# line 20: wapis b - a;
7	SUB	b	a	t2
8	RET	t2	-	-
9	LABEL	-	-	L2
10	RET	-	-	-
11	ENDFUNC	farq	-	-
# line 24: int32 main()
12	FUNC	main	0	-
# line 31: p.x meindalo 3;
13	STFLD	3	x	p
# line 32: p.y meindalo 7;
14	STFLD	7	y	p
# line 33: steps meindalo 0;
15	ASSIGN	0	-	steps
# line 35: jabtak (1 = 1)
16	LABEL	-	-	L3
17	IFNE	1	1	L4
# line 37: p.x meindalo p.x + 1;
18	FIELD	p	x	t3
19	ADD	t3	1	t4
20	STFLD	t4	x	p
# line 38: steps meindalo steps + 1;
21	ADD	steps	1	t5
22	ASSIGN	t5	-	steps
# line 39: agar (p.x = p.y)
23	FIELD	p	x	t6
24	FIELD	p	y	t7
25	IFNE	t6	t7	L5
# line 41: nikal;
26	GOTO	-	-	L4
27	LABEL	-	-	L5
28	GOTO	-	-	L3
29	LABEL	-	-	L4
# line 45: speed meindalo 2.5;
30	ASSIGN	2.5	-	speed
# line 46: wapis farq(p.x, origin.y) + steps;
31	FIELD	p	x	t8
32	FIELD	origin	y	t9
33	PARAM	t8	-	-
34	PARAM	t9	-	-
35	CALL	farq	2	t10
36	ADD	t10	steps	t11
37	RET	t11	-	-
38	ENDFUNC	main	-	-
# END quads=39 temps=11 labels=5
