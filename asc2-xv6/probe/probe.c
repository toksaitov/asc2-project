// The probe: the program that the proof kernel runs as init.
//
// It tries four things that the kernel must get right before any
// program of xv6 can run, and says on the console how each went:
//
//   a typed line arrives as it was edited (the run types probe.in:
//   two letters, ctrl+u, "help", Backspace, "lo");
//   a load from page 0 kills the process that makes it;
//   a child of fork changes its variables and not its parent's;
//   exec gives a program its variables as its file has them, and
//   zeros in the ones that have no starting value.
//
// For the last it changes its variables and execs itself. The last
// line it prints is "probe: done"; any line with FAILED is a fault of
// the kernel.

int fork(void);
int exit(void);
int wait(void);
int read(int, char*, int);
int exec(char*, char**);
int dup(int);
int sleep(int);
int open(char*, int);
int write(int, char*, int);
int mknod(char*, short, short);

#define O_RDWR 2

#define NZEROS 2048

int counter = 5;   // has a starting value, which comes from the file
int zeros[NZEROS]; // has none: two pages that exec clears
char *again[] = { "init", "again", 0 };

static void
print(char *s)
{
  int n;

  for(n = 0; s[n]; n++)
    ;
  write(1, s, n);
}

static void
printnum(int x)
{
  char buf[12];
  int i;

  i = sizeof(buf);
  buf[--i] = 0;
  do{
    buf[--i] = '0' + x % 10;
  }while((x /= 10) != 0);
  print(buf + i);
}

static void
fail(char *s)
{
  print("probe: FAILED, ");
  print(s);
  print("\n");
  exit();
}

// The number of words of zeros[] that are not zero.
static int
nonzeros(void)
{
  int i, n;

  n = 0;
  for(i = 0; i < NZEROS; i++)
    if(zeros[i] != 0)
      n++;
  return n;
}

// The second time around, after the exec.
static void
afterexec(char **argv)
{
  char *s, *t;

  for(s = argv[1], t = "again"; *s && *s == *t; s++, t++)
    ;
  if(*s != *t)
    fail("exec passed another argument");
  print("probe: after exec: counter ");
  printnum(counter);
  print(", ");
  printnum(nonzeros());
  print(" of ");
  printnum(NZEROS);
  print(" zeros changed\n");
  if(counter != 5 || nonzeros() != 0)
    fail("exec left the old variables");
  print("probe: done\n");
  for(;;)
    sleep(1000);
}

int
main(int argc, char **argv)
{
  int n, pid;
  volatile int *null;
  char line[32];

  if(argc == 2)
    afterexec(argv);

  // On a disk the first program makes the console, as init of xv6
  // does. Without a console nothing can be said.
  if(open("console", O_RDWR) < 0){
    mknod("console", 1, 1);
    if(open("console", O_RDWR) < 0)
      exit();
  }
  dup(0); // stdout
  dup(0); // stderr
  print("probe: started\n");

  // The typed line, with its new line.
  n = read(0, line, sizeof(line) - 1);
  if(n < 0)
    fail("read");
  line[n] = 0;
  print("probe: read ");
  printnum(n);
  print(" bytes: ");
  print(line);

  // A load from page 0: the kernel says that it kills the child.
  pid = fork();
  if(pid < 0)
    fail("fork");
  if(pid == 0){
    null = 0;
    counter = *null;
    fail("the child has read page 0");
  }
  if(wait() != pid)
    fail("wait");
  print("probe: the child that read page 0 is gone\n");

  // The child changes its variables.
  pid = fork();
  if(pid < 0)
    fail("fork");
  if(pid == 0){
    counter = 6;
    zeros[NZEROS - 1] = 1;
    print("probe: child: counter ");
    printnum(counter);
    print(", ");
    printnum(nonzeros());
    print(" zeros changed\n");
    exit();
  }
  if(wait() != pid)
    fail("wait");
  print("probe: parent: counter ");
  printnum(counter);
  print(", ");
  printnum(nonzeros());
  print(" zeros changed\n");
  if(counter != 5 || nonzeros() != 0)
    fail("the child has changed the variables of its parent");

  // The parent changes its own, and starts the program again.
  counter = 7;
  zeros[0] = 1;
  zeros[NZEROS - 1] = 1;
  exec("init", again);
  fail("exec");
}
