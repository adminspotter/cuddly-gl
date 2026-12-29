#include <tap++.h>

using namespace TAP;

#include "../cache.h"

struct no_c_expire_check
{
    bool operator()(uint64_t k, const char& v) { return v != 'c'; }
};

void test_create_delete(void)
{
    std::string test = "create/delete: ";
    BasicCache<char> *c = NULL;

    try
    {
        c = new BasicCache<char>();
    }
    catch (...)
    {
        fail(test + "constructor exception");
        return;
    }

    is(c->size(), 0, test + "expected size");

    try
    {
        delete c;
    }
    catch (...)
    {
        fail(test + "destructor exception");
    }
}

void test_no_reaper(void)
{
    std::string test = "no reaper: ";
    BasicCache<char> c(0, 0);

    is(c.size(), 0, test + "expected size");

    /* We can't really assert anything to validate that there's no reaper. */
}

void test_elements(void)
{
    std::string test = "elements: ";
    BasicCache<char> c;

    is(c.size(), 0, test + "expected initial size");
    c[1] = 'a';
    is(c.size(), 1, test + "expected element size");
    is(c[1], 'a', test + "expected entry");
    c.erase(1);
    is(c.size(), 0, test + "expected erased size");
}

void test_each(void)
{
    std::string test = "each: ";
    BasicCache<char> c;
    int count = 0;

    is(c.size(), 0, test + "expected initial size");
    c[1] = 'a';
    c[2] = 'b';
    c[3] = 'c';
    c[4] = 'd';
    c[5] = 'e';
    is(c.size(), 5, test + "expected filled size");
    c.each([&](char& e){diag(e == 'c'); ++count;});
    is(count, 5, test + "expected count");
}

void test_cleanup(void)
{
    std::string test = "cleanup: ";
    BasicCache<char> c(50, 75);

    is(c.size(), 0, test + "expected initial size");
    c[1] = 'a';
    c[2] = 'b';
    c[3] = 'c';
    c[4] = 'd';
    c[5] = 'e';
    isnt(c.size(), 0, test + "expected filled size");
    while (c.size() != 0)
        ;
    is(c.size(), 0, test + "expected cleaned size");
}

void test_expire_check(void)
{
    std::string test = "expire_check: ";
    BasicCache<char, noop_cleanup<char>, uint64_t, no_c_expire_check> c(50, 75);

    is(c.size(), 0, test + "expected initial size");
    c[1] = 'a';
    c[2] = 'b';
    c[3] = 'c';
    c[4] = 'd';
    c[5] = 'e';
    isnt(c.size(), 0, test + "expected filled size");
    while (c.size() != 1)
        ;
    is(c.size(), 1, test + "expected cleaned size");
}

int main(int argc, char **argv)
{
    plan(15);

    test_create_delete();
    test_no_reaper();
    test_elements();
    test_each();
    test_cleanup();
    test_expire_check();
    return exit_status();
}
