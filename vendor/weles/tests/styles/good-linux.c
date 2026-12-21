// SPDX-License-Identifier: GPL-2.0
/*
 * Counts what it is given.
 */
#include <linux/slab.h>

#define COUNT_MAX(a)		\
	do {			\
		if ((a) > 3)	\
			stop();	\
	} while (0)

struct entry {
	struct entry *next;
	int number;
};

int count_entries(struct entry *first, int limit);

int count_entries(struct entry *first, int limit)
{
	struct entry *e;
	bool found = false;
	int n = 0;

	for (e = first; e; e = e->next) {
		if (e->number > limit && !found &&
		    e->number != -1) {
			found = true;
			n++;
		} else {
			n += 2;
		}
	}

	switch (n) {
	case 0:
		n = 1;
		fallthrough;
	case 1:
		return -EINVAL;
	default:
		break;
	}

	e = kmalloc(sizeof(*e), GFP_KERNEL);
	if (!e)
		goto out;
	kfree(e);
out:
	return n;
}
