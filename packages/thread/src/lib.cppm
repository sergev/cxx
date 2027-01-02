// Package `thread`: starting threads and waiting for them.
//
//     auto sum = thread::spawn([&] { return algo::sum(numbers); });
//     other_work();
//     io::println("{}", sum.join());
//
//     thread::Pool pool;                    // a few threads for many functions
//     auto first = pool.spawn([&] { return search(files[0]); });
//     pool.parallel(files.size(), [&](usize i) { convert(files[i]); });
//
// The package `sync` helps threads to share data.
//
// A variable that is `thread_local` exists once in every thread. That is a part of the language
// and needs no package. Such variables are destroyed when their thread ends, before `join`
// returns.
//
// A panic in any thread ends the whole program.
export module thread;

export import :start;
export import :pool;
