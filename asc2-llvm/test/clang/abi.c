/*
    The calling convention of Alm in clang, as far as clang decides it: what
    a function's arguments and its result are in LLVM's intermediate
    representation. `clang.sh` compiles the file with `-O1 -emit-llvm` and
    FileCheck compares the output with the CHECK lines.
*/

#include <stdarg.h>

struct pair
{
    char c;
    short s;
};

struct wide
{
    int i;
    long long ll;
};

struct pair pair;
struct wide wide;

int take(struct pair p, struct wide w, char c, unsigned short s, long long ll, double d);
struct wide give(void);
signed char small(void);

/* A structure is a copy on the stack at a 4-byte boundary, a `char` or a
   `short` is extended to 32 bits, and a 64-bit number is passed whole. */
// CHECK-LABEL: define dso_local i32 @arguments()
// CHECK: call i32 @take(ptr noundef nonnull byval(%struct.pair) align 4 %{{.*}}, ptr noundef nonnull byval(%struct.wide) align 4 @wide, i8 noundef signext 1, i16 noundef zeroext 2, i64 noundef 3, double noundef 4.000000e+00)
int arguments(void)
{
    return take(pair, wide, 1, 2, 3, 4.0);
}

/* A small result comes back extended to 32 bits. */
// CHECK-LABEL: define dso_local {{.*}}i32 @results()
// CHECK: call signext i8 @small()
int results(void)
{
    return small();
}

/* The place of a structure that a function returns is a hidden first argument. */
// CHECK-LABEL: define dso_local void @structure(
// CHECK-SAME: ptr {{.*}}sret(%struct.wide) align 8 {{.*}}%agg.result, i32 noundef %i)
struct wide structure(int i)
{
    struct wide w = { i, i };

    return w;
}

/* `va_arg` reads whole 4-byte words: 4 bytes for an `int`, then 8 for a
   `long long` that lies at a 4-byte boundary, then 16 for a structure. */
// CHECK-LABEL: define dso_local i64 @variable(
// CHECK: %[[CUR:.*]] = load ptr, ptr %ap, align 4
// CHECK: %[[SECOND:.*]] = getelementptr inbounds nuw i8, ptr %[[CUR]], i32 4
// CHECK: load i32, ptr %[[CUR]], align 4
// CHECK: load i64, ptr %[[SECOND]], align 4
// CHECK: getelementptr inbounds nuw i8, ptr %[[CUR]], i32 28
long long variable(int count, ...)
{
    va_list ap;
    long long total = 0;

    va_start(ap, count);
    total += va_arg(ap, int);
    total += va_arg(ap, long long);
    total += va_arg(ap, struct wide).ll;
    va_end(ap);

    return total;
}

/* An empty structure takes no word: the call passes 1 and 99 alone, and
   `va_arg` of the structure leaves the pointer where it was, so that the
   `int` after it is the first word. */
struct empty
{
};

struct empty empty;

int after(int count, ...);

// CHECK-LABEL: define dso_local i32 @pass_empty()
// CHECK: call i32 (i32, ...) @after(i32 noundef 1, i32 noundef 99)
int pass_empty(void)
{
    return after(1, empty, 99);
}

// CHECK-LABEL: define dso_local i32 @after(
// CHECK: %[[CUR:.*]] = load ptr, ptr %ap, align 4
// CHECK: getelementptr inbounds nuw i8, ptr %[[CUR]], i32 4
// CHECK: load i32, ptr %[[CUR]], align 4
int after(int count, ...)
{
    va_list ap;
    int value;

    va_start(ap, count);
    va_arg(ap, struct empty);
    value = va_arg(ap, int);
    va_end(ap);

    return count + value;
}

/* `alloca` gives the alignment of the stack, 4 bytes. */
void use(char *p);

// CHECK-LABEL: define dso_local void @space(
// CHECK: alloca i8, i32 %n, align 4
void space(unsigned n)
{
    use(__builtin_alloca(n));
}
