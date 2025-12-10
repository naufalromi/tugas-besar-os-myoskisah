#include "header/scheduler/scheduler.h"
#include "header/stdlib/string.h"

uint32_t current_process_idx;
uint32_t next_process_idx;

void timer_isr(struct InterruptFrame frame){
    struct Context ctx = {
        .cpu = frame.cpu,
        .eip = frame.int_stack.eip,
        .cs = frame.int_stack.cs,
        .eflags = frame.int_stack.eflags,
        .esp = frame.cpu.stack.esp,
        .ss = 0x20 | 0x3,
        .page_directory_virtual_addr = paging_get_current_page_directory_addr()
    };

    scheduler_save_context_to_current_running_pcb(ctx);
    pic_ack(IRQ_TIMER);
    scheduler_switch_to_next_process();
}

void scheduler_init(void){
    process_manager_state.active_process_count = 0;
    current_process_idx = 0;
    next_process_idx    = 0;
    activate_timer_interrupt();
}

void scheduler_save_context_to_current_running_pcb(struct Context ctx){
    struct ProcessControlBlock *current_pcb = process_get_current_running_pcb_pointer();
    memcpy(&(*current_pcb).context, &ctx, sizeof(struct Context));
}

__attribute__((noreturn)) void scheduler_switch_to_next_process(void){
    struct ProcessControlBlock *prev_pcb = &_process_list[current_process_idx];

    if (process_manager_state._process_used[current_process_idx] &&
        prev_pcb->metadata.state == PROCESS_RUNNING) {
        prev_pcb->metadata.state = PROCESS_READY;
    }
    uint32_t i = current_process_idx + 1;
    if (i >= PROCESS_COUNT_MAX) i = 0;

    uint32_t found_idx = current_process_idx;
    for (uint32_t count = 0; count < PROCESS_COUNT_MAX; count++) {
        if (process_manager_state._process_used[i] && 
            _process_list[i].metadata.state == PROCESS_READY) {
            found_idx = i;
            break;
        }
        
        i++;
        if (i >= PROCESS_COUNT_MAX) i = 0;
    }

    current_process_idx = found_idx;
    
    struct ProcessControlBlock *next_pcb = &_process_list[current_process_idx];
    next_pcb->metadata.state = PROCESS_RUNNING;
    
    paging_use_page_directory(next_pcb->context.page_directory_virtual_addr);
    process_context_switch(next_pcb->context);
}