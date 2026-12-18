#pragma once

struct TestSummary {
    int passed = 0;
    int failed = 0;
};

TestSummary runAllTests();
