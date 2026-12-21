#include "count.h"

#include "llvm/ADT/StringRef.h"

#include <cassert>
#include <vector>

using namespace llvm;

namespace count {

/// Counts what it is given.
class Counter {
public:
  explicit Counter(int Limit) : Limit(Limit) {}

  int countAll(const std::vector<int> &Values) const {
    int Count = 0;
    for (int I = 0, E = Values.size(); I != E; ++I) {
      if (Values[I] > Limit)
        continue;
      ++Count;
    }
    assert(Count >= 0 && "a count is never negative");
    return Count;
  }

private:
  int Limit;
};

} // namespace count
