; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; The selected instructions run on the emulator (test/codegen.sh, part 2).
; `run` computes each operation of the groups of codegen/ on values that it
; reads from memory with volatile loads, so that the optimizer cannot fold
; them, and compares the result with the value the host computed. It
; returns 0 when every result is right, and the number of the first wrong
; one otherwise. It calls no function, so it needs nothing of the code
; generator beyond selection and the frame of a leaf. The harness is
; run-harness.s.
;
; The expected values were computed with 32-bit and 64-bit arithmetic of
; two's complement: x is -7, y and y2 are 3, big is 0x12345678, q1 is
; 0x1FFFFFFFF and q2 is 1. The bytes are 0x80 0x7F 0xFF 0x01 and the halves
; 0x8001 0x7FFE, written as words, so that the assembly has only `.long`.
; `labels` holds the addresses of three blocks of `run`.
; The variables are not `dso_local`, so that an offset is added with `add`
; and not written as `li sym+4`, which `asa` does not take.

@x = global i32 -7
@y = global i32 3
@y2 = global i32 3
@big = global i32 305419896
@q1 = global [2 x i32] [i32 -1, i32 1], align 8
@q2 = global [2 x i32] [i32 1, i32 0], align 8
@bytes = global i32 33521536
@halves = global i32 2147385345
@table = global [5 x i32] [i32 10, i32 20, i32 30, i32 40, i32 50]
@buf = global [2 x i32] zeroinitializer
@labels = global [3 x ptr] [ptr blockaddress(@run, %sw.ga.95), ptr blockaddress(@run, %sw.gb.95), ptr blockaddress(@run, %sw.gc.95)]

declare i32 @llvm.ctpop.i32(i32)

define i32 @run() {
entry:
  %x = load volatile i32, ptr @x
  %y = load volatile i32, ptr @y
  %y2 = load volatile i32, ptr @y2
  %big = load volatile i32, ptr @big
  %q1 = load volatile i64, ptr @q1, align 8
  %q2 = load volatile i64, ptr @q2, align 8
  br label %c1

; 1: x + y is -4
c1:
  %r.1 = add i32 %x, %y
  %ok.1 = icmp eq i32 %r.1, -4
  br i1 %ok.1, label %c2, label %fail

; 2: x - y is -10
c2:
  %r.2 = sub i32 %x, %y
  %ok.2 = icmp eq i32 %r.2, -10
  br i1 %ok.2, label %c3, label %fail

; 3: y - x is 10
c3:
  %r.3 = sub i32 %y, %x
  %ok.3 = icmp eq i32 %r.3, 10
  br i1 %ok.3, label %c4, label %fail

; 4: x & big is 305419896
c4:
  %r.4 = and i32 %x, %big
  %ok.4 = icmp eq i32 %r.4, 305419896
  br i1 %ok.4, label %c5, label %fail

; 5: x | y is -5
c5:
  %r.5 = or i32 %x, %y
  %ok.5 = icmp eq i32 %r.5, -5
  br i1 %ok.5, label %c6, label %fail

; 6: x ^ big is -305419903
c6:
  %r.6 = xor i32 %x, %big
  %ok.6 = icmp eq i32 %r.6, -305419903
  br i1 %ok.6, label %c7, label %fail

; 7: ~big is -305419897
c7:
  %r.7 = xor i32 %big, -1
  %ok.7 = icmp eq i32 %r.7, -305419897
  br i1 %ok.7, label %c8, label %fail

; 8: big << y is -1851608128
c8:
  %r.8 = shl i32 %big, %y
  %ok.8 = icmp eq i32 %r.8, -1851608128
  br i1 %ok.8, label %c9, label %fail

; 9: big >> 4, without a sign is 19088743
c9:
  %r.9 = lshr i32 %big, 4
  %ok.9 = icmp eq i32 %r.9, 19088743
  br i1 %ok.9, label %c10, label %fail

; 10: x >> y, with a sign is -1
c10:
  %r.10 = ashr i32 %x, %y
  %ok.10 = icmp eq i32 %r.10, -1
  br i1 %ok.10, label %c11, label %fail

; 11: x >> y, without a sign is 536870911
c11:
  %r.11 = lshr i32 %x, %y
  %ok.11 = icmp eq i32 %r.11, 536870911
  br i1 %ok.11, label %c12, label %fail

; 12: x * y is -21
c12:
  %r.12 = mul i32 %x, %y
  %ok.12 = icmp eq i32 %r.12, -21
  br i1 %ok.12, label %c13, label %fail

; 13: big * big, the lower 32 bits is 502585408
c13:
  %r.13 = mul i32 %big, %big
  %ok.13 = icmp eq i32 %r.13, 502585408
  br i1 %ok.13, label %c14, label %fail

; 14: x * 1000 is -7000
c14:
  %r.14 = mul i32 %x, 1000
  %ok.14 = icmp eq i32 %r.14, -7000
  br i1 %ok.14, label %c15, label %fail

; 15: x + 32768, a number of 17 bits is 32761
c15:
  %r.15 = add i32 %x, 32768
  %ok.15 = icmp eq i32 %r.15, 32761
  br i1 %ok.15, label %c16, label %fail

; 16: big + 0x10001 is 305485433
c16:
  %r.16 = add i32 %big, 65537
  %ok.16 = icmp eq i32 %r.16, 305485433
  br i1 %ok.16, label %c17, label %fail

; 17: the byte of big + 0x10, its sign extended is -120
c17:
  %t.17 = add i32 %big, 16
  %t8.17 = trunc i32 %t.17 to i8
  %r.17 = sext i8 %t8.17 to i32
  %ok.17 = icmp eq i32 %r.17, -120
  br i1 %ok.17, label %c18, label %fail

; 18: the half of big + 0x8000, its sign extended is -10632
c18:
  %t.18 = add i32 %big, 32768
  %t16.18 = trunc i32 %t.18 to i16
  %r.18 = sext i16 %t16.18 to i32
  %ok.18 = icmp eq i32 %r.18, -10632
  br i1 %ok.18, label %c19, label %fail

; 19: x & 0xFFFF is 65529
c19:
  %r.19 = and i32 %x, 65535
  %ok.19 = icmp eq i32 %r.19, 65529
  br i1 %ok.19, label %c20, label %fail

; 20: x & 0xFF is 249
c20:
  %r.20 = and i32 %x, 255
  %ok.20 = icmp eq i32 %r.20, 249
  br i1 %ok.20, label %c21, label %fail

; 21: popcount(big) is 13
c21:
  %r.21 = call i32 @llvm.ctpop.i32(i32 %big)
  %ok.21 = icmp eq i32 %r.21, 13
  br i1 %ok.21, label %c22, label %fail

; 22: bytes[0], its sign extended is -128
c22:
  %t8.22 = load volatile i8, ptr @bytes
  %r.22 = sext i8 %t8.22 to i32
  %ok.22 = icmp eq i32 %r.22, -128
  br i1 %ok.22, label %c23, label %fail

; 23: bytes[0], with zeros is 128
c23:
  %t8.23 = load volatile i8, ptr @bytes
  %r.23 = zext i8 %t8.23 to i32
  %ok.23 = icmp eq i32 %r.23, 128
  br i1 %ok.23, label %c24, label %fail

; 24: bytes[1], its sign extended is 127
c24:
  %p.24 = getelementptr i8, ptr @bytes, i32 1
  %t8.24 = load volatile i8, ptr %p.24
  %r.24 = sext i8 %t8.24 to i32
  %ok.24 = icmp eq i32 %r.24, 127
  br i1 %ok.24, label %c25, label %fail

; 25: halves[0], its sign extended is -32767
c25:
  %t16.25 = load volatile i16, ptr @halves
  %r.25 = sext i16 %t16.25 to i32
  %ok.25 = icmp eq i32 %r.25, -32767
  br i1 %ok.25, label %c26, label %fail

; 26: halves[0], with zeros is 32769
c26:
  %t16.26 = load volatile i16, ptr @halves
  %r.26 = zext i16 %t16.26 to i32
  %ok.26 = icmp eq i32 %r.26, 32769
  br i1 %ok.26, label %c27, label %fail

; 27: halves[1], its sign extended is 32766
c27:
  %p.27 = getelementptr i16, ptr @halves, i32 1
  %t16.27 = load volatile i16, ptr %p.27
  %r.27 = sext i16 %t16.27 to i32
  %ok.27 = icmp eq i32 %r.27, 32766
  br i1 %ok.27, label %c28, label %fail

; 28: the low byte of big stored at buf + 1, buf[0] read is 30720
c28:
  %t8.28 = trunc i32 %big to i8
  %p.28 = getelementptr i8, ptr @buf, i32 1
  store volatile i8 %t8.28, ptr %p.28
  %r.28 = load volatile i32, ptr @buf
  %ok.28 = icmp eq i32 %r.28, 30720
  br i1 %ok.28, label %c29, label %fail

; 29: the low half of big stored at buf + 6, buf[1] read is 1450704896
c29:
  %t16.29 = trunc i32 %big to i16
  %p.29 = getelementptr i16, ptr @buf, i32 3
  store volatile i16 %t16.29, ptr %p.29
  %q.29 = getelementptr i32, ptr @buf, i32 1
  %r.29 = load volatile i32, ptr %q.29
  %ok.29 = icmp eq i32 %r.29, 1450704896
  br i1 %ok.29, label %c30, label %fail

; 30: table[3], an address with an offset is 40
c30:
  %p.30 = getelementptr i32, ptr @table, i32 3
  %r.30 = load volatile i32, ptr %p.30
  %ok.30 = icmp eq i32 %r.30, 40
  br i1 %ok.30, label %c31, label %fail

; 31: (x eq y) as a number is 0
c31:
  %c.31 = icmp eq i32 %x, %y
  %t.31 = zext i1 %c.31 to i32
  store volatile i32 %t.31, ptr @buf
  %r.31 = load volatile i32, ptr @buf
  %ok.31 = icmp eq i32 %r.31, 0
  br i1 %ok.31, label %c32, label %fail

; 32: (x ne y) as a number is 1
c32:
  %c.32 = icmp ne i32 %x, %y
  %t.32 = zext i1 %c.32 to i32
  store volatile i32 %t.32, ptr @buf
  %r.32 = load volatile i32, ptr @buf
  %ok.32 = icmp eq i32 %r.32, 1
  br i1 %ok.32, label %c33, label %fail

; 33: (x slt y) as a number is 1
c33:
  %c.33 = icmp slt i32 %x, %y
  %t.33 = zext i1 %c.33 to i32
  store volatile i32 %t.33, ptr @buf
  %r.33 = load volatile i32, ptr @buf
  %ok.33 = icmp eq i32 %r.33, 1
  br i1 %ok.33, label %c34, label %fail

; 34: (x sge y) as a number is 0
c34:
  %c.34 = icmp sge i32 %x, %y
  %t.34 = zext i1 %c.34 to i32
  store volatile i32 %t.34, ptr @buf
  %r.34 = load volatile i32, ptr @buf
  %ok.34 = icmp eq i32 %r.34, 0
  br i1 %ok.34, label %c35, label %fail

; 35: (x sle y) as a number is 1
c35:
  %c.35 = icmp sle i32 %x, %y
  %t.35 = zext i1 %c.35 to i32
  store volatile i32 %t.35, ptr @buf
  %r.35 = load volatile i32, ptr @buf
  %ok.35 = icmp eq i32 %r.35, 1
  br i1 %ok.35, label %c36, label %fail

; 36: (x sgt y) as a number is 0
c36:
  %c.36 = icmp sgt i32 %x, %y
  %t.36 = zext i1 %c.36 to i32
  store volatile i32 %t.36, ptr @buf
  %r.36 = load volatile i32, ptr @buf
  %ok.36 = icmp eq i32 %r.36, 0
  br i1 %ok.36, label %c37, label %fail

; 37: (x ult y) as a number is 0
c37:
  %c.37 = icmp ult i32 %x, %y
  %t.37 = zext i1 %c.37 to i32
  store volatile i32 %t.37, ptr @buf
  %r.37 = load volatile i32, ptr @buf
  %ok.37 = icmp eq i32 %r.37, 0
  br i1 %ok.37, label %c38, label %fail

; 38: (x uge y) as a number is 1
c38:
  %c.38 = icmp uge i32 %x, %y
  %t.38 = zext i1 %c.38 to i32
  store volatile i32 %t.38, ptr @buf
  %r.38 = load volatile i32, ptr @buf
  %ok.38 = icmp eq i32 %r.38, 1
  br i1 %ok.38, label %c39, label %fail

; 39: (x ule y) as a number is 0
c39:
  %c.39 = icmp ule i32 %x, %y
  %t.39 = zext i1 %c.39 to i32
  store volatile i32 %t.39, ptr @buf
  %r.39 = load volatile i32, ptr @buf
  %ok.39 = icmp eq i32 %r.39, 0
  br i1 %ok.39, label %c40, label %fail

; 40: (x ugt y) as a number is 1
c40:
  %c.40 = icmp ugt i32 %x, %y
  %t.40 = zext i1 %c.40 to i32
  store volatile i32 %t.40, ptr @buf
  %r.40 = load volatile i32, ptr @buf
  %ok.40 = icmp eq i32 %r.40, 1
  br i1 %ok.40, label %c41, label %fail

; 41: (y eq y2) as a number is 1
c41:
  %c.41 = icmp eq i32 %y, %y2
  %t.41 = zext i1 %c.41 to i32
  store volatile i32 %t.41, ptr @buf
  %r.41 = load volatile i32, ptr @buf
  %ok.41 = icmp eq i32 %r.41, 1
  br i1 %ok.41, label %c42, label %fail

; 42: (y ne y2) as a number is 0
c42:
  %c.42 = icmp ne i32 %y, %y2
  %t.42 = zext i1 %c.42 to i32
  store volatile i32 %t.42, ptr @buf
  %r.42 = load volatile i32, ptr @buf
  %ok.42 = icmp eq i32 %r.42, 0
  br i1 %ok.42, label %c43, label %fail

; 43: (y slt y2) as a number is 0
c43:
  %c.43 = icmp slt i32 %y, %y2
  %t.43 = zext i1 %c.43 to i32
  store volatile i32 %t.43, ptr @buf
  %r.43 = load volatile i32, ptr @buf
  %ok.43 = icmp eq i32 %r.43, 0
  br i1 %ok.43, label %c44, label %fail

; 44: (y sge y2) as a number is 1
c44:
  %c.44 = icmp sge i32 %y, %y2
  %t.44 = zext i1 %c.44 to i32
  store volatile i32 %t.44, ptr @buf
  %r.44 = load volatile i32, ptr @buf
  %ok.44 = icmp eq i32 %r.44, 1
  br i1 %ok.44, label %c45, label %fail

; 45: (y sle y2) as a number is 1
c45:
  %c.45 = icmp sle i32 %y, %y2
  %t.45 = zext i1 %c.45 to i32
  store volatile i32 %t.45, ptr @buf
  %r.45 = load volatile i32, ptr @buf
  %ok.45 = icmp eq i32 %r.45, 1
  br i1 %ok.45, label %c46, label %fail

; 46: (y sgt y2) as a number is 0
c46:
  %c.46 = icmp sgt i32 %y, %y2
  %t.46 = zext i1 %c.46 to i32
  store volatile i32 %t.46, ptr @buf
  %r.46 = load volatile i32, ptr @buf
  %ok.46 = icmp eq i32 %r.46, 0
  br i1 %ok.46, label %c47, label %fail

; 47: (y ult y2) as a number is 0
c47:
  %c.47 = icmp ult i32 %y, %y2
  %t.47 = zext i1 %c.47 to i32
  store volatile i32 %t.47, ptr @buf
  %r.47 = load volatile i32, ptr @buf
  %ok.47 = icmp eq i32 %r.47, 0
  br i1 %ok.47, label %c48, label %fail

; 48: (y uge y2) as a number is 1
c48:
  %c.48 = icmp uge i32 %y, %y2
  %t.48 = zext i1 %c.48 to i32
  store volatile i32 %t.48, ptr @buf
  %r.48 = load volatile i32, ptr @buf
  %ok.48 = icmp eq i32 %r.48, 1
  br i1 %ok.48, label %c49, label %fail

; 49: (y ule y2) as a number is 1
c49:
  %c.49 = icmp ule i32 %y, %y2
  %t.49 = zext i1 %c.49 to i32
  store volatile i32 %t.49, ptr @buf
  %r.49 = load volatile i32, ptr @buf
  %ok.49 = icmp eq i32 %r.49, 1
  br i1 %ok.49, label %c50, label %fail

; 50: (y ugt y2) as a number is 0
c50:
  %c.50 = icmp ugt i32 %y, %y2
  %t.50 = zext i1 %c.50 to i32
  store volatile i32 %t.50, ptr @buf
  %r.50 = load volatile i32, ptr @buf
  %ok.50 = icmp eq i32 %r.50, 0
  br i1 %ok.50, label %c51, label %fail

; 51: if (x eq y) is 0
c51:
  %c.51 = icmp eq i32 %x, %y
  br i1 %c.51, label %br.t.51, label %br.f.51
br.t.51:
  br label %br.end.51
br.f.51:
  br label %br.end.51
br.end.51:
  %r.51 = phi i32 [ 1, %br.t.51 ], [ 0, %br.f.51 ]
  %ok.51 = icmp eq i32 %r.51, 0
  br i1 %ok.51, label %c52, label %fail

; 52: if (x ne y) is 1
c52:
  %c.52 = icmp ne i32 %x, %y
  br i1 %c.52, label %br.t.52, label %br.f.52
br.t.52:
  br label %br.end.52
br.f.52:
  br label %br.end.52
br.end.52:
  %r.52 = phi i32 [ 1, %br.t.52 ], [ 0, %br.f.52 ]
  %ok.52 = icmp eq i32 %r.52, 1
  br i1 %ok.52, label %c53, label %fail

; 53: if (x slt y) is 1
c53:
  %c.53 = icmp slt i32 %x, %y
  br i1 %c.53, label %br.t.53, label %br.f.53
br.t.53:
  br label %br.end.53
br.f.53:
  br label %br.end.53
br.end.53:
  %r.53 = phi i32 [ 1, %br.t.53 ], [ 0, %br.f.53 ]
  %ok.53 = icmp eq i32 %r.53, 1
  br i1 %ok.53, label %c54, label %fail

; 54: if (x sge y) is 0
c54:
  %c.54 = icmp sge i32 %x, %y
  br i1 %c.54, label %br.t.54, label %br.f.54
br.t.54:
  br label %br.end.54
br.f.54:
  br label %br.end.54
br.end.54:
  %r.54 = phi i32 [ 1, %br.t.54 ], [ 0, %br.f.54 ]
  %ok.54 = icmp eq i32 %r.54, 0
  br i1 %ok.54, label %c55, label %fail

; 55: if (x sle y) is 1
c55:
  %c.55 = icmp sle i32 %x, %y
  br i1 %c.55, label %br.t.55, label %br.f.55
br.t.55:
  br label %br.end.55
br.f.55:
  br label %br.end.55
br.end.55:
  %r.55 = phi i32 [ 1, %br.t.55 ], [ 0, %br.f.55 ]
  %ok.55 = icmp eq i32 %r.55, 1
  br i1 %ok.55, label %c56, label %fail

; 56: if (x sgt y) is 0
c56:
  %c.56 = icmp sgt i32 %x, %y
  br i1 %c.56, label %br.t.56, label %br.f.56
br.t.56:
  br label %br.end.56
br.f.56:
  br label %br.end.56
br.end.56:
  %r.56 = phi i32 [ 1, %br.t.56 ], [ 0, %br.f.56 ]
  %ok.56 = icmp eq i32 %r.56, 0
  br i1 %ok.56, label %c57, label %fail

; 57: if (x ult y) is 0
c57:
  %c.57 = icmp ult i32 %x, %y
  br i1 %c.57, label %br.t.57, label %br.f.57
br.t.57:
  br label %br.end.57
br.f.57:
  br label %br.end.57
br.end.57:
  %r.57 = phi i32 [ 1, %br.t.57 ], [ 0, %br.f.57 ]
  %ok.57 = icmp eq i32 %r.57, 0
  br i1 %ok.57, label %c58, label %fail

; 58: if (x uge y) is 1
c58:
  %c.58 = icmp uge i32 %x, %y
  br i1 %c.58, label %br.t.58, label %br.f.58
br.t.58:
  br label %br.end.58
br.f.58:
  br label %br.end.58
br.end.58:
  %r.58 = phi i32 [ 1, %br.t.58 ], [ 0, %br.f.58 ]
  %ok.58 = icmp eq i32 %r.58, 1
  br i1 %ok.58, label %c59, label %fail

; 59: if (x ule y) is 0
c59:
  %c.59 = icmp ule i32 %x, %y
  br i1 %c.59, label %br.t.59, label %br.f.59
br.t.59:
  br label %br.end.59
br.f.59:
  br label %br.end.59
br.end.59:
  %r.59 = phi i32 [ 1, %br.t.59 ], [ 0, %br.f.59 ]
  %ok.59 = icmp eq i32 %r.59, 0
  br i1 %ok.59, label %c60, label %fail

; 60: if (x ugt y) is 1
c60:
  %c.60 = icmp ugt i32 %x, %y
  br i1 %c.60, label %br.t.60, label %br.f.60
br.t.60:
  br label %br.end.60
br.f.60:
  br label %br.end.60
br.end.60:
  %r.60 = phi i32 [ 1, %br.t.60 ], [ 0, %br.f.60 ]
  %ok.60 = icmp eq i32 %r.60, 1
  br i1 %ok.60, label %c61, label %fail

; 61: if (y eq y2) is 1
c61:
  %c.61 = icmp eq i32 %y, %y2
  br i1 %c.61, label %br.t.61, label %br.f.61
br.t.61:
  br label %br.end.61
br.f.61:
  br label %br.end.61
br.end.61:
  %r.61 = phi i32 [ 1, %br.t.61 ], [ 0, %br.f.61 ]
  %ok.61 = icmp eq i32 %r.61, 1
  br i1 %ok.61, label %c62, label %fail

; 62: if (y ne y2) is 0
c62:
  %c.62 = icmp ne i32 %y, %y2
  br i1 %c.62, label %br.t.62, label %br.f.62
br.t.62:
  br label %br.end.62
br.f.62:
  br label %br.end.62
br.end.62:
  %r.62 = phi i32 [ 1, %br.t.62 ], [ 0, %br.f.62 ]
  %ok.62 = icmp eq i32 %r.62, 0
  br i1 %ok.62, label %c63, label %fail

; 63: if (y slt y2) is 0
c63:
  %c.63 = icmp slt i32 %y, %y2
  br i1 %c.63, label %br.t.63, label %br.f.63
br.t.63:
  br label %br.end.63
br.f.63:
  br label %br.end.63
br.end.63:
  %r.63 = phi i32 [ 1, %br.t.63 ], [ 0, %br.f.63 ]
  %ok.63 = icmp eq i32 %r.63, 0
  br i1 %ok.63, label %c64, label %fail

; 64: if (y sge y2) is 1
c64:
  %c.64 = icmp sge i32 %y, %y2
  br i1 %c.64, label %br.t.64, label %br.f.64
br.t.64:
  br label %br.end.64
br.f.64:
  br label %br.end.64
br.end.64:
  %r.64 = phi i32 [ 1, %br.t.64 ], [ 0, %br.f.64 ]
  %ok.64 = icmp eq i32 %r.64, 1
  br i1 %ok.64, label %c65, label %fail

; 65: if (y sle y2) is 1
c65:
  %c.65 = icmp sle i32 %y, %y2
  br i1 %c.65, label %br.t.65, label %br.f.65
br.t.65:
  br label %br.end.65
br.f.65:
  br label %br.end.65
br.end.65:
  %r.65 = phi i32 [ 1, %br.t.65 ], [ 0, %br.f.65 ]
  %ok.65 = icmp eq i32 %r.65, 1
  br i1 %ok.65, label %c66, label %fail

; 66: if (y sgt y2) is 0
c66:
  %c.66 = icmp sgt i32 %y, %y2
  br i1 %c.66, label %br.t.66, label %br.f.66
br.t.66:
  br label %br.end.66
br.f.66:
  br label %br.end.66
br.end.66:
  %r.66 = phi i32 [ 1, %br.t.66 ], [ 0, %br.f.66 ]
  %ok.66 = icmp eq i32 %r.66, 0
  br i1 %ok.66, label %c67, label %fail

; 67: if (y ult y2) is 0
c67:
  %c.67 = icmp ult i32 %y, %y2
  br i1 %c.67, label %br.t.67, label %br.f.67
br.t.67:
  br label %br.end.67
br.f.67:
  br label %br.end.67
br.end.67:
  %r.67 = phi i32 [ 1, %br.t.67 ], [ 0, %br.f.67 ]
  %ok.67 = icmp eq i32 %r.67, 0
  br i1 %ok.67, label %c68, label %fail

; 68: if (y uge y2) is 1
c68:
  %c.68 = icmp uge i32 %y, %y2
  br i1 %c.68, label %br.t.68, label %br.f.68
br.t.68:
  br label %br.end.68
br.f.68:
  br label %br.end.68
br.end.68:
  %r.68 = phi i32 [ 1, %br.t.68 ], [ 0, %br.f.68 ]
  %ok.68 = icmp eq i32 %r.68, 1
  br i1 %ok.68, label %c69, label %fail

; 69: if (y ule y2) is 1
c69:
  %c.69 = icmp ule i32 %y, %y2
  br i1 %c.69, label %br.t.69, label %br.f.69
br.t.69:
  br label %br.end.69
br.f.69:
  br label %br.end.69
br.end.69:
  %r.69 = phi i32 [ 1, %br.t.69 ], [ 0, %br.f.69 ]
  %ok.69 = icmp eq i32 %r.69, 1
  br i1 %ok.69, label %c70, label %fail

; 70: if (y ugt y2) is 0
c70:
  %c.70 = icmp ugt i32 %y, %y2
  br i1 %c.70, label %br.t.70, label %br.f.70
br.t.70:
  br label %br.end.70
br.f.70:
  br label %br.end.70
br.end.70:
  %r.70 = phi i32 [ 1, %br.t.70 ], [ 0, %br.f.70 ]
  %ok.70 = icmp eq i32 %r.70, 0
  br i1 %ok.70, label %c71, label %fail

; 71: x < 100 is 1
c71:
  %c.71 = icmp slt i32 %x, 100
  %r.71 = zext i1 %c.71 to i32
  %ok.71 = icmp eq i32 %r.71, 1
  br i1 %ok.71, label %c72, label %fail

; 72: x > y ? 11 : 22 is 22
c72:
  %c.72 = icmp sgt i32 %x, %y
  %r.72 = select i1 %c.72, i32 11, i32 22
  %ok.72 = icmp eq i32 %r.72, 22
  br i1 %ok.72, label %c73, label %fail

; 73: x <u y ? x + 1 : y + 2 is 5
c73:
  %c.73 = icmp ult i32 %x, %y
  %t.73 = add i32 %x, 1
  %f.73 = add i32 %y, 2
  %r.73 = select i1 %c.73, i32 %t.73, i32 %f.73
  %ok.73 = icmp eq i32 %r.73, 5
  br i1 %ok.73, label %c74, label %fail

; 74: q1 + q2, the lower half is 0
c74:
  %w.74 = add i64 %q1, %q2
  %r.74 = trunc i64 %w.74 to i32
  %ok.74 = icmp eq i32 %r.74, 0
  br i1 %ok.74, label %c75, label %fail

; 75: q1 + q2, the upper half is 2
c75:
  %w.75 = add i64 %q1, %q2
  %h.75 = lshr i64 %w.75, 32
  %r.75 = trunc i64 %h.75 to i32
  %ok.75 = icmp eq i32 %r.75, 2
  br i1 %ok.75, label %c76, label %fail

; 76: q1 - q2, the lower half is -2
c76:
  %w.76 = sub i64 %q1, %q2
  %r.76 = trunc i64 %w.76 to i32
  %ok.76 = icmp eq i32 %r.76, -2
  br i1 %ok.76, label %c77, label %fail

; 77: q1 - q2, the upper half is 1
c77:
  %w.77 = sub i64 %q1, %q2
  %h.77 = lshr i64 %w.77, 32
  %r.77 = trunc i64 %h.77 to i32
  %ok.77 = icmp eq i32 %r.77, 1
  br i1 %ok.77, label %c78, label %fail

; 78: q2 - q1, the lower half is 2
c78:
  %w.78 = sub i64 %q2, %q1
  %r.78 = trunc i64 %w.78 to i32
  %ok.78 = icmp eq i32 %r.78, 2
  br i1 %ok.78, label %c79, label %fail

; 79: q2 - q1, the upper half is -2
c79:
  %w.79 = sub i64 %q2, %q1
  %h.79 = lshr i64 %w.79, 32
  %r.79 = trunc i64 %h.79 to i32
  %ok.79 = icmp eq i32 %r.79, -2
  br i1 %ok.79, label %c80, label %fail

; 80: q1 << 4, the lower half is -16
c80:
  %w.80 = shl i64 %q1, 4
  %r.80 = trunc i64 %w.80 to i32
  %ok.80 = icmp eq i32 %r.80, -16
  br i1 %ok.80, label %c81, label %fail

; 81: q1 << 4, the upper half is 31
c81:
  %w.81 = shl i64 %q1, 4
  %h.81 = lshr i64 %w.81, 32
  %r.81 = trunc i64 %h.81 to i32
  %ok.81 = icmp eq i32 %r.81, 31
  br i1 %ok.81, label %c82, label %fail

; 82: q1 << 36, the lower half is 0
c82:
  %w.82 = shl i64 %q1, 36
  %r.82 = trunc i64 %w.82 to i32
  %ok.82 = icmp eq i32 %r.82, 0
  br i1 %ok.82, label %c83, label %fail

; 83: q1 << 36, the upper half is -16
c83:
  %w.83 = shl i64 %q1, 36
  %h.83 = lshr i64 %w.83, 32
  %r.83 = trunc i64 %h.83 to i32
  %ok.83 = icmp eq i32 %r.83, -16
  br i1 %ok.83, label %c84, label %fail

; 84: q1 >> 4, without a sign, the lower half is 536870911
c84:
  %w.84 = lshr i64 %q1, 4
  %r.84 = trunc i64 %w.84 to i32
  %ok.84 = icmp eq i32 %r.84, 536870911
  br i1 %ok.84, label %c85, label %fail

; 85: q1 >> 4, without a sign, the upper half is 0
c85:
  %w.85 = lshr i64 %q1, 4
  %h.85 = lshr i64 %w.85, 32
  %r.85 = trunc i64 %h.85 to i32
  %ok.85 = icmp eq i32 %r.85, 0
  br i1 %ok.85, label %c86, label %fail

; 86: (q2 - q1) >> 4, with a sign, the lower half is -536870912
c86:
  %d.86 = sub i64 %q2, %q1
  %w.86 = ashr i64 %d.86, 4
  %r.86 = trunc i64 %w.86 to i32
  %ok.86 = icmp eq i32 %r.86, -536870912
  br i1 %ok.86, label %c87, label %fail

; 87: (q2 - q1) >> 4, with a sign, the upper half is -1
c87:
  %d.87 = sub i64 %q2, %q1
  %w.87 = ashr i64 %d.87, 4
  %h.87 = lshr i64 %w.87, 32
  %r.87 = trunc i64 %h.87 to i32
  %ok.87 = icmp eq i32 %r.87, -1
  br i1 %ok.87, label %c88, label %fail

; 88: (q2 - q1) >> 40, with a sign, the lower half is -1
c88:
  %d.88 = sub i64 %q2, %q1
  %w.88 = ashr i64 %d.88, 40
  %r.88 = trunc i64 %w.88 to i32
  %ok.88 = icmp eq i32 %r.88, -1
  br i1 %ok.88, label %c89, label %fail

; 89: (q2 - q1) >> 40, with a sign, the upper half is -1
c89:
  %d.89 = sub i64 %q2, %q1
  %w.89 = ashr i64 %d.89, 40
  %h.89 = lshr i64 %w.89, 32
  %r.89 = trunc i64 %h.89 to i32
  %ok.89 = icmp eq i32 %r.89, -1
  br i1 %ok.89, label %c90, label %fail

; 90: q1 < q2, with a sign is 0
c90:
  %c.90 = icmp slt i64 %q1, %q2
  %r.90 = zext i1 %c.90 to i32
  %ok.90 = icmp eq i32 %r.90, 0
  br i1 %ok.90, label %c91, label %fail

; 91: q2 - q1 < q1, with a sign is 1
c91:
  %d.91 = sub i64 %q2, %q1
  %c.91 = icmp slt i64 %d.91, %q1
  %r.91 = zext i1 %c.91 to i32
  %ok.91 = icmp eq i32 %r.91, 1
  br i1 %ok.91, label %c92, label %fail

; 92: q2 - q1 < q1, without a sign is 0
c92:
  %d.92 = sub i64 %q2, %q1
  %c.92 = icmp ult i64 %d.92, %q1
  %r.92 = zext i1 %c.92 to i32
  %ok.92 = icmp eq i32 %r.92, 0
  br i1 %ok.92, label %c93, label %fail

; 93: q1 == q1 + 0x100000000 - 0x100000000 is 1
c93:
  %a.93 = add i64 %q1, 4294967296
  %b.93 = sub i64 %a.93, 4294967296
  %c.93 = icmp eq i64 %b.93, %q1
  %r.93 = zext i1 %c.93 to i32
  %ok.93 = icmp eq i32 %r.93, 1
  br i1 %ok.93, label %c94, label %fail

; 94: switch (y) with cases 0 to 4 through a jump table is 13
c94:
  switch i32 %y, label %sw.d.94 [ i32 0, label %sw.0.94 i32 1, label %sw.1.94 i32 2, label %sw.2.94 i32 3, label %sw.3.94 i32 4, label %sw.4.94 ]
sw.0.94:
  br label %sw.end.94
sw.1.94:
  br label %sw.end.94
sw.2.94:
  br label %sw.end.94
sw.3.94:
  br label %sw.end.94
sw.4.94:
  br label %sw.end.94
sw.d.94:
  br label %sw.end.94
sw.end.94:
  %r.94 = phi i32 [ 10, %sw.0.94 ], [ 11, %sw.1.94 ], [ 12, %sw.2.94 ], [ 13, %sw.3.94 ], [ 14, %sw.4.94 ], [ 0, %sw.d.94 ]
  %ok.94 = icmp eq i32 %r.94, 13
  br i1 %ok.94, label %c95, label %fail

; 95: goto *labels[y - 2], the second of three blocks is 22
c95:
  %t.95 = sub i32 %y, 2
  %p.95 = getelementptr [3 x ptr], ptr @labels, i32 0, i32 %t.95
  %a.95 = load volatile ptr, ptr %p.95
  indirectbr ptr %a.95, [label %sw.ga.95, label %sw.gb.95, label %sw.gc.95]
sw.ga.95:
  br label %sw.gend.95
sw.gb.95:
  br label %sw.gend.95
sw.gc.95:
  br label %sw.gend.95
sw.gend.95:
  %r.95 = phi i32 [ 21, %sw.ga.95 ], [ 22, %sw.gb.95 ], [ 23, %sw.gc.95 ]
  %ok.95 = icmp eq i32 %r.95, 22
  br i1 %ok.95, label %c96, label %fail

; 96: asm add %1 %0 with y in %0 and x in %1 is -4
c96:
  %r.96 = call i32 asm "add $1 $0", "=r,r,0"(i32 %x, i32 %y)
  %ok.96 = icmp eq i32 %r.96, -4
  br i1 %ok.96, label %c97, label %fail

; 97: asm lr of the memory of table[1] is 20
c97:
  %p.97 = getelementptr i32, ptr @table, i32 1
  %r.97 = call i32 asm "lr $1 $0", "=r,*m"(ptr elementtype(i32) %p.97)
  %ok.97 = icmp eq i32 %r.97, 20
  br i1 %ok.97, label %c98, label %fail

; 98: asm with x bound to r7 and y to r1, the sum in r0 is -4
c98:
  %r.98 = call i32 asm sideeffect "mov r7 r0\0Aadd r1 r0", "={r0},{r7},{r1},~{memory},~{cc}"(i32 %x, i32 %y)
  %ok.98 = icmp eq i32 %r.98, -4
  br i1 %ok.98, label %c99, label %fail

; 99: asm with an immediate is -12345
c99:
  %r.99 = call i32 asm "li $1 $0", "=r,i"(i32 -12345)
  %ok.99 = icmp eq i32 %r.99, -12345
  br i1 %ok.99, label %c100, label %fail

c100:
  ret i32 0

fail:
  %n = phi i32 [ 1, %c1 ], [ 2, %c2 ], [ 3, %c3 ], [ 4, %c4 ], [ 5, %c5 ], [ 6, %c6 ], [ 7, %c7 ], [ 8, %c8 ], [ 9, %c9 ], [ 10, %c10 ], [ 11, %c11 ], [ 12, %c12 ], [ 13, %c13 ], [ 14, %c14 ], [ 15, %c15 ], [ 16, %c16 ], [ 17, %c17 ], [ 18, %c18 ], [ 19, %c19 ], [ 20, %c20 ], [ 21, %c21 ], [ 22, %c22 ], [ 23, %c23 ], [ 24, %c24 ], [ 25, %c25 ], [ 26, %c26 ], [ 27, %c27 ], [ 28, %c28 ], [ 29, %c29 ], [ 30, %c30 ], [ 31, %c31 ], [ 32, %c32 ], [ 33, %c33 ], [ 34, %c34 ], [ 35, %c35 ], [ 36, %c36 ], [ 37, %c37 ], [ 38, %c38 ], [ 39, %c39 ], [ 40, %c40 ], [ 41, %c41 ], [ 42, %c42 ], [ 43, %c43 ], [ 44, %c44 ], [ 45, %c45 ], [ 46, %c46 ], [ 47, %c47 ], [ 48, %c48 ], [ 49, %c49 ], [ 50, %c50 ], [ 51, %br.end.51 ], [ 52, %br.end.52 ], [ 53, %br.end.53 ], [ 54, %br.end.54 ], [ 55, %br.end.55 ], [ 56, %br.end.56 ], [ 57, %br.end.57 ], [ 58, %br.end.58 ], [ 59, %br.end.59 ], [ 60, %br.end.60 ], [ 61, %br.end.61 ], [ 62, %br.end.62 ], [ 63, %br.end.63 ], [ 64, %br.end.64 ], [ 65, %br.end.65 ], [ 66, %br.end.66 ], [ 67, %br.end.67 ], [ 68, %br.end.68 ], [ 69, %br.end.69 ], [ 70, %br.end.70 ], [ 71, %c71 ], [ 72, %c72 ], [ 73, %c73 ], [ 74, %c74 ], [ 75, %c75 ], [ 76, %c76 ], [ 77, %c77 ], [ 78, %c78 ], [ 79, %c79 ], [ 80, %c80 ], [ 81, %c81 ], [ 82, %c82 ], [ 83, %c83 ], [ 84, %c84 ], [ 85, %c85 ], [ 86, %c86 ], [ 87, %c87 ], [ 88, %c88 ], [ 89, %c89 ], [ 90, %c90 ], [ 91, %c91 ], [ 92, %c92 ], [ 93, %c93 ], [ 94, %sw.end.94 ], [ 95, %sw.gend.95 ], [ 96, %c96 ], [ 97, %c97 ], [ 98, %c98 ], [ 99, %c99 ]
  ret i32 %n
}
