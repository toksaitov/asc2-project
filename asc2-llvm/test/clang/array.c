/*
    The builtins of the dot-product unit in clang: each `__builtin_alm_*`
    calls its intrinsic, and the register of `__builtin_alm_array_set` and
    `__builtin_alm_array_get` is a constant of 0-2 or 4-6. `clang.sh`
    compiles the file with `-O1 -emit-llvm` and FileCheck compares the
    output with the CHECK lines, then compiles it with each of BAD3, BAD7 and
    BADVAR defined, which clang must refuse with the ERR lines.
*/

#include <alm_array.h>

#if defined(BAD3)
// ERR3: error: argument value 3 is outside the valid range [0, 2]
void bad(int v) { __builtin_alm_array_set(3, v); }
#elif defined(BAD7)
// ERR7: error: argument value 7 is outside the valid range [4, 6]
int bad(void) { return __builtin_alm_array_get(7); }
#elif defined(BADVAR)
// ERRVAR: error: argument to '__builtin_alm_array_get' must be a constant integer
int bad(int r) { return __builtin_alm_array_get(r); }
#else

// CHECK-LABEL: define{{.*}} i32 @scalar(
// CHECK:       call i32 @llvm.alm.dot4(i32 %acc, i32 %a, i32 %b)
// CHECK:       call i32 @llvm.alm.ssat(i32
// CHECK:       call i32 @llvm.alm.usat(i32
// CHECK:       call {{.*}}i32 @llvm.ctpop.i32(i32
int scalar(int acc, int a, int b, unsigned u)
{
    int d = __builtin_alm_dot4(acc, a, b);
    return __builtin_alm_ssat(d) + __builtin_alm_usat(d) + __builtin_alm_popcnt(u);
}

// CHECK-LABEL: define{{.*}} i32 @registers(
// CHECK:       call void @llvm.alm.array.set(i32 0, i32 %v)
// CHECK:       call void @llvm.alm.array.set(i32 2, i32 %v)
// CHECK:       call void @llvm.alm.array.set(i32 4, i32 %v)
// CHECK:       call void @llvm.alm.array.set(i32 6, i32 %v)
// CHECK:       call i32 @llvm.alm.array.get(i32 5)
int registers(int v)
{
    __builtin_alm_array_set(ALM_W0, v);
    __builtin_alm_array_set(ALM_W2, v);
    __builtin_alm_array_set(ALM_X0, v);
    __builtin_alm_array_set(ALM_X2, v);
    return __builtin_alm_array_get(ALM_X1);
}

// The array keeps its state, so the calls stay, each in its place.
// CHECK-LABEL: define{{.*}} i32 @array(
// CHECK:       call void @llvm.alm.xsh(i32 %byte)
// CHECK-NEXT:  call void @llvm.alm.xsh(i32 %byte)
// CHECK-NEXT:  call void @llvm.alm.learn(i32 %errors)
// CHECK-NEXT:  call i32 @llvm.alm.dotv(i32 %acc)
int array(int byte, int errors, int acc)
{
    __builtin_alm_xsh(byte);
    __builtin_alm_xsh(byte);
    __builtin_alm_learn(errors);
    return __builtin_alm_dotv(acc);
}

// `dotm` reads the three sums from `acc` and writes the new ones to `out`.
// CHECK-LABEL: define{{.*}} void @rows(
// CHECK:       [[A0:%.*]] = load i32, ptr %acc
// CHECK:       [[A1:%.*]] = load i32, ptr
// CHECK:       [[A2:%.*]] = load i32, ptr
// CHECK:       [[S:%.*]] = {{.*}}call { i32, i32, i32 } @llvm.alm.dotm(i32 [[A0]], i32 [[A1]], i32 [[A2]])
// CHECK:       extractvalue { i32, i32, i32 } [[S]], 0
// CHECK:       extractvalue { i32, i32, i32 } [[S]], 1
// CHECK:       extractvalue { i32, i32, i32 } [[S]], 2
void rows(const int *acc, int *out)
{
    __builtin_alm_dotm(acc, out);
}

#endif
