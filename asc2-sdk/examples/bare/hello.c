/*
    hello.c: the first program in C for the bare machine. It prints a line
    on the console and then a division of two numbers of 64 bits, which the
    CPU has no instruction for: the compiler calls a function of its
    runtime library, and the linker adds it to the program.
*/

// Prints a byte on the console; the routine is in `alm/bare/console.o`
void put_char(int c);

// The numbers are variables that another file could change, so the
// compiler leaves the division to the program
unsigned long long number = 1000000000000;
unsigned long long divisor = 7;

static void print(const char *text)
{
    while (*text != '\0') {
        put_char(*text);
        ++text;
    }
}

// Prints a number in decimal: the digits come out last first, so they wait
// in an array
static void print_number(unsigned long long number)
{
    char digits[20];
    int count = 0;

    do {
        digits[count] = (char) ('0' + number % 10);
        ++count;
        number /= 10;
    } while (number != 0);

    while (count > 0) {
        --count;
        put_char(digits[count]);
    }
}

int main(void)
{
    print("Hello from C!\n");

    print_number(number);
    print(" / ");
    print_number(divisor);
    print(" = ");
    print_number(number / divisor);
    print("\n");

    return 0;
}
