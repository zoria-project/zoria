#include <vector>
#include <iostream>
using namespace std;
namespace a {
    int f (int x);
}
int f(int x) {
	int count = 0;
	for (int I = 0; I < 3; I++) {
		count++;
	}
	if(x) {
		return 1;
	} else {
		std::cout << "a" << std::endl;
	}
	assert(x > 0);
	/* old */
	return count;
}
