/*
 * count prints how many arguments it was given.
 */
#include <sys/types.h>

#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "count.h"

struct entry {
	struct entry	*next;
	int		 number;
};

enum colour { RED, GREEN } c;

static const int table[] = {
	1, 2, 3,
	4, 5, 6,
};

static void	usage(void);
static int	run(int, char *[]);

int
main(int argc, char *argv[])
{
	int ch, n;
	const char *errstr;

	n = 0;
	while ((ch = getopt(argc, argv, "an:")) != -1) {
		switch (ch) {
		case 'a':
			n = 1;
			/* FALLTHROUGH */
		case 'n':
			n = strtonum(optarg, 0, 10, &errstr);
			if (errstr != NULL)
				errx(1, "number is %s: %s", errstr, optarg);
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	for (;;) {
		if (n > 3 &&
		    argc != 0)
			break;
		else if (argc == 0) {
			n++;
			n++;
		} else
			n--;
	}
	do {
		n--;
	} while (n > 0);
	return run(argc, argv);
}

static int
run(int argc, char *argv[])
{
	int i;

	for (i = 0; i < argc; i++)
		if (argv[i][0] == '-')
			printf("%s (%d)\n", argv[i], -i);
	if (argc < 0)
		goto out;
	return 0;
out:
	return -1;
}

static void
usage(void)
{
	fprintf(stderr, "usage: %s [-a] [-n number]\n", getprogname());
	exit(1);
}
