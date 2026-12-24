#pragma once

// Init the level
void initLevel();

// Make sure everything is well formatted
void checkLevel(bool verbose=true);

// Utility functions
std::vector<int> from(int a, int b);
std::vector<int> from(std::vector<int> a={}, std::vector<int> b={}, std::vector<int> c={}, std::vector<int> d={}, std::vector<int> e={}, std::vector<int> f={}, std::vector<int> g={}, std::vector<int> h={});
