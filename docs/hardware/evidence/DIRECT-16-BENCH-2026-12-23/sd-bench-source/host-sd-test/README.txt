Apply SD-Bench-Source.patch to source commit 0776eb2ba3b9a4f4c8c5f6147b63ce9937996c5e.
Build host fixture from this directory:
cc -std=c11 -Wall -Wextra -Werror -I . -I <firmware>/main <firmware>/main/sd_storage.c test.c -o sdtest
./sdtest
This mocks GPIO and IDF calls to verify lifecycle/frequency/no-format invariants;
it does not establish physical electrical or timing performance.
