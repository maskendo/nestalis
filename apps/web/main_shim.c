/* The toolchain names main (int argc, char **argv) "__main_argc_argv" but the page calls "main":
   this "main" passes the arguments on to it. */
extern int __main_argc_argv (int argc, char **argv);
int nestalis_web_main (int argc, char **argv) __asm__ ("main");
int nestalis_web_main (int argc, char **argv)
{
   return __main_argc_argv (argc, argv);
}
