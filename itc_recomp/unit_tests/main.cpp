// The unit tests' executable (docs/archived_docs/unit-tests.md): the tests registered by
// TEST in this folder's files, run by unit_tests::RunTests (the environment
// set up first).

#include "unit_tests/framework.h"

int main(int argc, char** argv) {
  return unit_tests::RunTests(argc, argv);
}
