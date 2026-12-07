# CITU-TAC v1 input=examples/output/ex2_marks.atree
# IDX	OP	ARG1	ARG2	RESULT
0	GLOBAL	marks	int16[5]	-
# line 6: khali bharo()
1	FUNC	bharo	0	-
# line 8: marks[0] meindalo 45;
2	STIDX	45	0	marks
# line 9: marks[1] meindalo 72;
3	STIDX	72	1	marks
# line 10: marks[2] meindalo 38;
4	STIDX	38	2	marks
# line 11: marks[3] meindalo 91;
5	STIDX	91	3	marks
# line 12: marks[4] meindalo 60;
6	STIDX	60	4	marks
7	RET	-	-	-
8	ENDFUNC	bharo	-	-
# line 15: int16 main()
9	FUNC	main	0	-
# line 22: bharo();
10	CALL	bharo	0	-
# line 23: max meindalo marks[0];
11	INDEX	marks	0	t1
12	ASSIGN	t1	-	max
# line 24: pass meindalo 0;
13	ASSIGN	0	-	pass
# line 25: fail meindalo 0;
14	ASSIGN	0	-	fail
# line 26: i meindalo 0;
15	ASSIGN	0	-	i
# line 28: jabtak (i < 5)
16	LABEL	-	-	L1
17	IFGE	i	5	L2
# line 30: agar (marks[i] > max)
18	INDEX	marks	i	t2
19	IFLE	t2	max	L3
# line 32: max meindalo marks[i];
20	INDEX	marks	i	t3
21	ASSIGN	t3	-	max
22	LABEL	-	-	L3
# line 35: agar (marks[i] > 49)
23	INDEX	marks	i	t4
24	IFLE	t4	49	L4
# line 37: pass meindalo pass + 1;
25	ADD	pass	1	t5
26	ASSIGN	t5	-	pass
27	GOTO	-	-	L5
28	LABEL	-	-	L4
# line 41: fail meindalo fail + 1;
29	ADD	fail	1	t6
30	ASSIGN	t6	-	fail
31	LABEL	-	-	L5
# line 44: i meindalo i + 1;
32	ADD	i	1	t7
33	ASSIGN	t7	-	i
34	GOTO	-	-	L1
35	LABEL	-	-	L2
# line 46: wapis max;
36	RET	max	-	-
37	ENDFUNC	main	-	-
# END quads=38 temps=7 labels=5
