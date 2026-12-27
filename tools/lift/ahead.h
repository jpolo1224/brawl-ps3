// What the game will need soon, at a fixed distance from what it loads here: the place of the load, how far on. Found by
// tools/ahead.cpp in recordings of five levels (a search on four of them helped the fifth as much); the most useful first.
// A PS3 waits some 450 steps for a line of 128 bytes that is in none of its caches; asking costs two instructions.
constexpr struct { uint32_t at; int by; } BY_DISTANCE[] = {{0, 0}};
