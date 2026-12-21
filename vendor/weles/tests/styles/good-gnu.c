/* Count the arguments.  */

#include <stdio.h>
#include <stdlib.h>

struct entry
{
  struct entry *next;
  int number;
};

/* Return how many entries follow FIRST.  */
static int
count_entries (struct entry *first, int limit)
{
  int n = 0;

  while (first != NULL)
    {
      if (first->number > limit
          && first->number != -1)
        {
          n++;
          first = first->next;
        }
      else
        first = first->next;
    }
  return n;
}

int
main (void)
{
  printf ("%d\n", count_entries (NULL, (int) sizeof (int)));
  return EXIT_SUCCESS;
}
