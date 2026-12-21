// Tests whose main keeps many large runtime objects as locals need a larger stack than a process starts with.
// Windows gives the main thread its size at link time (/STACK, CMakeLists.txt's bt2_large_stack); on Linux the
// main thread's stack is the system's limit, so the test runs on a thread of BT2_TEST_STACK_BYTES instead.
#pragma once
#ifdef BT2_TEST_STACK_BYTES
#include <pthread.h>
#include <cstdio>
#include <cstdlib>

inline int runOnLargeStack(int (*body)()) {
    struct Call {int (*body)();int result=1;} call{body};
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes,BT2_TEST_STACK_BYTES);
    pthread_t thread;
    const auto run=[](void* argument)->void* {auto* c=static_cast<Call*>(argument);c->result=c->body();return nullptr;};
    if(pthread_create(&thread,&attributes,run,&call)) {std::fprintf(stderr,"Cannot start the test's thread\n");return 1;}
    pthread_join(thread,nullptr);
    pthread_attr_destroy(&attributes);
    return call.result;
}
#else
inline int runOnLargeStack(int (*body)()) {return body();}
#endif
