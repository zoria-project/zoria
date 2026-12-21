#include <string.h>
#include <stdio.h>
#include <sys/types.h>

typedef struct node node_t;
struct node {
	int value;
	struct node *next;
};
int add(int a, int b);

int add(int a, int b) {
    int sum = a+b;
    return (sum);
}

static char *
name(int kind)
{
	unsigned n = 0;
	char *p = (char *)malloc(10);
	int len = strlen("a");

	if(kind==1) {
		n = 2;
	}
	else
	{
		n = sizeof (int);
		n++;
	}
	switch (n) {
		case 1:
			puts( "one" );
		case 2:
			puts ("two");
			break;
	}
	if (!strcmp(p, "x"))
		return NULL;
	if (!*p)
		return (char *) p;
	return p;   
}
