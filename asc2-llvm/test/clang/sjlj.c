/*
    `__builtin_setjmp` and `__builtin_longjmp` in clang: the setjmp stores
    `fp` in the first word of the buffer and `sp` in the third, then calls
    `llvm.eh.sjlj.setjmp`, which the code generator lowers; the longjmp calls
    `llvm.eh.sjlj.longjmp` and does not come back. `clang.sh` compiles the
    file with `-O1 -emit-llvm` and FileCheck compares the output with the
    CHECK lines.
*/

// CHECK-LABEL: define{{.*}} i32 @setjmp_buf(ptr noundef {{.*}}%buf)
// CHECK:       [[FP:%.*]] = {{.*}}call ptr @llvm.frameaddress.p0(i32 0)
// CHECK-NEXT:  store ptr [[FP]], ptr %buf
// CHECK-NEXT:  [[SP:%.*]] = {{.*}}call ptr @llvm.stacksave.p0()
// CHECK-NEXT:  [[SLOT:%.*]] = getelementptr inbounds {{.*}}i8, ptr %buf, i32 8
// CHECK-NEXT:  store ptr [[SP]], ptr [[SLOT]]
// CHECK-NEXT:  [[R:%.*]] = {{.*}}call i32 @llvm.eh.sjlj.setjmp(ptr {{.*}}%buf)
// CHECK-NEXT:  ret i32 [[R]]
int setjmp_buf(void **buf)
{
    return __builtin_setjmp(buf);
}

// CHECK-LABEL: define{{.*}} void @longjmp_buf(ptr noundef %buf)
// CHECK:       call void @llvm.eh.sjlj.longjmp(ptr %buf)
// CHECK-NEXT:  unreachable
void longjmp_buf(void **buf)
{
    __builtin_longjmp(buf, 1);
}
