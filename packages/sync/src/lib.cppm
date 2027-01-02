// Package `sync`: sharing data between threads.
//
//     sync::Mutex<Vec<Str>> names;          // a value that only one thread uses at a time
//     names.lock()->push("Ann");
//
//     sync::Atomic<u64> count;              // a number that changes in one step
//     count.add(1);
//
//     sync::SharedMutex<Settings> settings; // a value that many can read, or one can change
//     settings.read()->language;
//
//     sync::Channel<Job> jobs;              // a queue from some threads to others
//     jobs.send(job);
//
//     auto shared = sync::Arc<Mutex<Queue>>::make();   // owned by all threads that use it
//
// The package `thread` starts threads.
export module sync;

export import :atomic;
export import :mutex;
export import :shared;
export import :channel;
export import :arc;
