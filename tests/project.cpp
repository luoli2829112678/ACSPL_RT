#include "ACSPL.hpp"
#include "engine.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
std::uint64_t ticks;
std::uint64_t HRAPL_TestClock() { return ticks * 1000000; }
void HRAPL_Expect(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
void HRAPL_CheckFault(const ACSPL& c, unsigned id) {
    const auto fault = c.HRAPL_GetFault(id);
    HRAPL_Expect(fault.empty(), fault);
}
void HRAPL_FinishBuffer(ACSPL& c, unsigned id) {
    for (int i = 0; i < 100 && c.HRAPL_GetStatus(id) == ACSPL::Status::running; ++i) {
        ++ticks;
        c.RT(id);
        HRAPL_CheckFault(c,id);
    }
    HRAPL_Expect(c.HRAPL_GetStatus(id) == ACSPL::Status::compiled, "buffer did not finish");
}

void HRAPL_ProjectTest() {
    ACSPL c;
    c.HRAPL_Initialize(128, HRAPL_TestClock);
    c.HRAPL_AddDBuffer("examples/shared.dbuf");
    c.HRAPL_DeclareGlobal("GLOBAL INT serialNumber = 6");
    c.HRAPL_AddBuffer(0, "examples/producer.pro");
    c.HRAPL_AddBuffer(1, "examples/consumer.pro");
    c.HRAPL_CompileProject();
    HRAPL_CheckFault(c,0);
    HRAPL_CheckFault(c,1);
    HRAPL_Expect(c.HRAPL_GetVariableValue(0,"serialNumber") == 6, "terminal initial");
    c.HRAPL_SetVariableValue(0,"serialNumber",9);
    c.HRAPL_SetBreakpoint(0,2);
    c.HRAPL_DebugBuffer(0);
    for (int i=0; i<100; ++i) c.RT(0);
    HRAPL_Expect(c.HRAPL_GetProgramState(0) == 7 && c.HRAPL_GetVariableValue(0,"starts") == 10, "breakpoint");
    c.HRAPL_StartBuffer(1);
    for (int i=0; i<5; ++i) c.RT(1);
    for (auto bit : {"running","compiled","suspended"})
        HRAPL_Expect(c.HRAPL_GetVariableValue(1, bit) == 1, bit);
    HRAPL_Expect(c.HRAPL_IsWaiting(1), "consumer did not wait");
    c.HRAPL_StepBuffer(0);
    c.RT(0);
    HRAPL_Expect(c.HRAPL_GetVariableValue(1,"starts")==11, "shared after step");
    c.HRAPL_ResumeBuffer(0);
    HRAPL_FinishBuffer(c,0);
    HRAPL_FinishBuffer(c,1);
    HRAPL_Expect(c.HRAPL_GetVariableValue(1,"received") == 5, "struct, array, string or global method");
    HRAPL_Expect(c.HRAPL_GetVariableValue(0,"seq") == 3, "global function result");
    c.HRAPL_CompileProject();
    HRAPL_CheckFault(c,1);
    HRAPL_Expect(c.HRAPL_GetVariableValue(1,"count")==0, "GLOBAL must reset");
    c.HRAPL_ResetBuffer(0);
    c.HRAPL_ResetBuffer(1);
    c.HRAPL_CompileBuffer(1);
    HRAPL_CheckFault(c,1);
    HRAPL_Expect(c.HRAPL_GetVariableValue(1,"starts")==11, "STATIC lost");
    HRAPL_Expect(c.HRAPL_GetVariableValue(1,"serialNumber")==9, "terminal storage lost");
    c.HRAPL_AddBuffer(2,"tests/invalid.pro");
    c.HRAPL_CompileProject();
    HRAPL_Expect(c.HRAPL_GetFault(2).find("line 1")!=std::string::npos, "missing compile fault");
    HRAPL_Expect(c.HRAPL_GetVariableValue(1,"starts")==11, "failed transaction");
    c.HRAPL_Initialize();
    c.HRAPL_AddDBuffer("tests/invalid.pro");
    c.HRAPL_AddBuffer(0,"examples/producer.pro");
    c.HRAPL_CompileProject();
    HRAPL_Expect(c.HRAPL_GetFault(0).find("D-Buffer line 1")!=std::string::npos,"missing D-Buffer error");
    c.HRAPL_Initialize();
    c.HRAPL_AddBuffer(0,"examples/system_variables.pro");
    c.HRAPL_StartBuffer(0);
    HRAPL_FinishBuffer(c,0);
    HRAPL_Expect(c.HRAPL_GetVariableValue(0,"period")==1 && c.HRAPL_GetVariableValue(0,"state")==3,
                 "CTIME or PST read");
    for (int i=0; i<1000; ++i) c.RT(0);
}

void HRAPL_CompileError(const std::string& source, const std::string& declarations = {}) {
    try { (void)acspl::HRAPL_Compile(source,128,declarations); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error("unexpected compile success: " + source);
}

void HRAPL_Execute(const std::string& source, double expected, bool fails = false, bool declare_result = true) {
    const auto p = acspl::HRAPL_Compile(declare_result ? "REAL result\n" + source : source);
    acspl::Machine m(p, HRAPL_TestClock);
    for (int i = 0; i < 128; ++i) {
        ++ticks;
        const auto status = m.HRAPL_Step();
        if (status == acspl::Status::fault || status == acspl::Status::done) {
            HRAPL_Expect((status == acspl::Status::fault) == fails, "unexpected status: " + m.fault + source);
            if (!fails) HRAPL_Expect(m.HRAPL_Get("result") == expected, "result mismatch: " + source);
            return;
        }
    }
    throw std::runtime_error("execution timeout");
}
}

int main() try {
    HRAPL_ProjectTest();
    HRAPL_Execute(acspl::HRAPL_ReadFile("examples/routines.pro"),16.5,false,false);
    HRAPL_Execute("INT twice(INT n)\nresult=twice(twice(2))+twice(3)\nSTOP\n"
                  "INT twice(INT n){\nWAIT 3\nRET n*2\n}",14);
    HRAPL_Execute("STRUCT Pair {\nINT value\nREAL data(2)\n}\n"
                  "VOID setPair(Pair obj)\nPair item\nsetPair(item)\n"
                  "result=item.value+item.data(1)\nSTOP\nVOID setPair(Pair obj){\n"
                  "obj.value=2\nobj.data(1)=7\nRET\n}",9);
    HRAPL_Execute("REAL compute(REAL x)\nresult=compute(CTIME);result=result+1\nSTOP\n"
                  "REAL compute(REAL x){\nTILL x=1\nRET x+1\n}",3);
    HRAPL_Execute("INT offset = 30\nMFLAGS0.#USER2=1\nOUT(1).(offset+1)=1\n"
                  "result=IN0.0+MFLAGS(0).#USER2+OUT(1).31\nSTOP",0);
    HRAPL_Execute("INT one()\nBLOCK\nIF 0\nresult=one()\nELSE\nresult=one()+1\nEND\nEND\nSTOP\n"
                  "INT one(){\nRET 1\n}",2);
    for (auto source : {"OUT(0).32=1", "OUT(0).(-1)=1", "OUT(0).3=2", "VEL(64)=2", "CTIME=2",
        "result=IN(-1)", "result=MFLAGS(1.5)", "result=OUT(1).32"})
        HRAPL_Execute(std::string(source)+"\nSTOP",0,true);
    HRAPL_Execute("INT f()\nresult=f()\nSTOP\nINT f(){\nRET f()\n}",0,true);
    HRAPL_Execute("INT f()\nresult=f()\nSTOP\nINT f(){\nWAIT 1\n}",0,true);
    for (auto source : {"IN(0).2=1","PST(0)=0","VEL(0).1=1","GLOBAL STATIC INT v",
        "VOID f(INT n)\nf(0)","INT f(INT n)\nREAL f(INT n){\nRET 1\n}",
        "INT f(INT REF n)\nINT x\nx=f(1)\nSTOP\nINT f(INT REF n){\nRET n\n}",
        "VOID f()\nINT v\nv=f()\nSTOP\nVOID f(){\nRET\n}"})
        HRAPL_CompileError(std::string(source)+"\nSTOP");
    HRAPL_CompileError("STOP","GLOBAL INT v\nv=3");
    HRAPL_CompileError("GLOBAL REAL n\nSTOP","GLOBAL INT n");
    HRAPL_CompileError("STRUCT LeftType {\nINT v\n}\nSTRUCT RightType {\nINT v\n}\n"
                       "VOID take(LeftType obj)\nRightType x\ntake(x)\nSTOP\nVOID take(LeftType obj){\nRET\n}");
    HRAPL_CompileError("INT compute()\nTILL compute()\nSTOP\nINT compute(){\nRET 1\n}");
    HRAPL_CompileError("STOP","ON 1\nRET");
    HRAPL_CompileError("STOP","INT missing(INT arg)");
    (void)acspl::HRAPL_Compile("GLOBAL INT n\nn = inc(n)\nSTOP",128,
        "GLOBAL INT n\nINT FASTCALL inc(INT x){\nRET x+1\n}");
    std::cout << "Project tests passed\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
