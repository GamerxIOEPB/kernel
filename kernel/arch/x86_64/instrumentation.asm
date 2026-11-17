; M37 compiler instrumentation entry stubs.
;
; GCC emits calls to __cyg_profile_func_enter/exit from every instrumented C
; function. Modules resolve the same names through the kernel export table,
; which maps them to these stubs. The stubs carry ENDBR64 so an indirect call
; from an instrumented module is a valid IBT target; they tail-call the C
; bodies, which must run before the bootstrap %fs:0x28 guard exists and
; therefore carry no canary themselves.

BITS 64

extern instrumentation_callback_enter
extern instrumentation_callback_exit

section .text

global __cyg_profile_func_enter
__cyg_profile_func_enter:
    endbr64
    jmp instrumentation_callback_enter

global __cyg_profile_func_exit
__cyg_profile_func_exit:
    endbr64
    jmp instrumentation_callback_exit
