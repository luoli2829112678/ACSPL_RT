#include "ACSPL.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void STEE_Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::string STEE_Fixture(const std::filesystem::path& directory, const char* name, const char* contents) {
    const auto path = directory / name;
    std::ofstream script(path);
    script.exceptions(std::ios::badbit | std::ios::failbit);
    script << contents;
    script.close();
    return path.u8string();
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    try {
        const std::filesystem::path directory(argv[1]);
        ACSPL project;
        project.addBuffer(0, STEE_Fixture(directory, "globals-writer.prg",
            "GLOBAL INT shared, points(2)\nGLOBAL STRING word(8) = \"one\"\n"
            "INT GLOBAL CONST increase = 1\nINT localValue = 9\n"
            "shared = shared + increase; points(1) = 13; word = word + \"!\"\nSTOP\n"));
        project.addBuffer(1, STEE_Fixture(directory, "globals-reader.prg",
            "INT GLOBAL shared, points(2)\nSTRING GLOBAL word(8)\n"
            "GLOBAL INT CONST increase = 1\nINT localValue, stringOK\n"
            "localValue = shared + points(1); stringOK = (word = \"one!\")\nSTOP\n"));
        project.compileProject();
        project.setVariableValue(1, "shared", 3);
        project.startBuffer(0);
        project.RT(0);
        STEE_Require(project.getVariableValue(1, "shared") == 4, "GLOBAL scalar write was not shared");
        project.RT(0);
        project.clearBufferVariables(0);
        STEE_Require(project.getVariableValue(0, "localValue") == 0, "local clear changed behavior");
        project.compileBuffer(0);
        STEE_Require(project.getVariableValue(0, "shared") == 4, "recompile lost active shared storage");
        project.startBuffer(1);
        project.RT(1);
        project.RT(1);
        STEE_Require(project.getVariableValue(1, "localValue") == 17, "GLOBAL array write was not shared");
        STEE_Require(project.getVariableValue(1, "stringOK") == 1, "GLOBAL STRING write was not shared");

        project.addBuffer(2, STEE_Fixture(directory, "globals-conflict.prg", "GLOBAL REAL shared\nSTOP\n"));
        bool rejected = false;
        try {
            project.compileProject();
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        STEE_Require(rejected, "incompatible GLOBAL type compiled");
        STEE_Require(project.getVariableValue(0, "shared") == 4, "failed compile replaced active globals");
        STEE_Require(project.getVariableValue(1, "localValue") == 17, "failed compile replaced local storage");
        ACSPL definitions;
        definitions.addBuffer(0, STEE_Fixture(directory, "globals-const-a.prg", "GLOBAL INT CONST limit = 1\nSTOP\n"));
        definitions.addBuffer(1, STEE_Fixture(directory, "globals-const-b.prg", "GLOBAL INT CONST limit = 2\nSTOP\n"));
        definitions.compileBuffer(0);
        rejected = false;
        try {
            definitions.compileBuffer(1);
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        STEE_Require(rejected, "incompatible GLOBAL CONST value compiled");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
