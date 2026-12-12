#pragma once

#include <string>
#include <vector>


void log_line(const std::string& text);

long long now_ms();

bool integer(const std::string& text, long long& value);

std::vector<std::string> words(const std::string& text);
