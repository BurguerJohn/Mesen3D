// Offline pose bridge, runs the same armature solver as the emulator.
#include "../src/pose.h"
#include <fstream>
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    std::ofstream out(argv[1], std::ios::binary);
    mq::Motion s;
    while (std::cin >> s.pose >> s.ticks >> s.direction >> s.frame >> s.angle) {
        mq::M joints[mq::bones];
        mq::PoseSolver::solve(joints, s);
        out.write((char*)joints, sizeof(joints));
    }
    return out.good() ? 0 : 1;
}
