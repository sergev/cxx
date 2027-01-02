// A server that keeps values for other programs. One request and one answer per line:
//
//     SET <key> <value>       OK
//     GET <key>               = <value>, or NONE
//     DEL <key>               OK, or NONE
//     ADD <key> <number>      = <sum>
//     EXPIRE <key> <seconds>  OK, or NONE
//     KEYS [prefix]           = <count>, then one key per line
//     STATS                   = <text>
//     PING                    OK
//     QUIT                    ends the connection
//     SHUTDOWN                ends the server
//
// Other answers start with ERROR. The values survive a restart, because every change is written to a
// file first.
export module store;

export import :table;
export import :journal;
export import :server;
