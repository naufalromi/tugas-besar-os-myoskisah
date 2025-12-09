#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"
#include "header/scheduler/scheduler.h"

struct ProcessManagerState process_manager_state = {
    .active_process_count = 0,
    ._process_used = {false}
};

struct ProcessControlBlock* process_get_current_running_pcb_pointer(void){
    for (uint32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (process_manager_state._process_used[i] && _process_list[i].metadata.state == PROCESS_RUNNING)
            return &_process_list[i];
    }
    return NULL;
}

struct ProcessControlBlock _process_list[PROCESS_COUNT_MAX];

int32_t process_create_user_process(struct EXT2DriverRequest request) {
    int32_t retcode = PROCESS_CREATE_SUCCESS; 
    
    if (process_manager_state.active_process_count >= PROCESS_COUNT_MAX) {
        retcode = PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;
        goto exit_cleanup;
    }

    // Ensure entrypoint is not located at kernel's section at higher half
    if ((uint32_t) request.buf >= KERNEL_VIRTUAL_ADDRESS_BASE) {
        retcode = PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT;
        goto exit_cleanup;
    }

    // Check whether memory is enough for the executable and additional frame for user stack
    uint32_t page_frame_count_needed = ceil_div(request.buffer_size + PAGE_FRAME_SIZE, PAGE_FRAME_SIZE);
    if (!paging_allocate_check(page_frame_count_needed) || page_frame_count_needed > PROCESS_PAGE_FRAME_COUNT_MAX) {
        retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
        goto exit_cleanup;
    }

    // Process PCB 
    int32_t p_index = process_list_get_inactive_index();
    struct ProcessControlBlock *new_pcb = &(_process_list[p_index]);

    memcpy(&new_pcb->metadata.name, request.name, 8);
    new_pcb->metadata.pid = process_generate_new_pid(); // Keep this one
    new_pcb->metadata.state = PROCESS_READY;

    struct PageDirectory* current_pd = paging_get_current_page_directory_addr();
    // create new Virtual Address
    struct PageDirectory* new_pd = paging_create_new_page_directory();

    // --- CRITICAL FIX START ---
    // 1. Allocate memory for the executable
    paging_allocate_user_page_frame(new_pd, request.buf);
    // 2. Store the USER VIRTUAL ADDRESS (request.buf), not the physical/kernel address
    new_pcb->memory.virtual_addr_used[0] = request.buf;

    // 3. Allocate memory for the stack
    paging_allocate_user_page_frame(new_pd, (void*)0xBFFFFFFC);
    // 4. Store the USER VIRTUAL ADDRESS for the stack
    new_pcb->memory.virtual_addr_used[1] = (void*)0xBFFFFFFC;

    new_pcb->memory.page_frame_used_count = 2;
    // --- CRITICAL FIX END ---
    
    process_manager_state._process_used[p_index] = true;
    process_manager_state.active_process_count++;

    char filename_buffer[32];
    memcpy(filename_buffer, request.name, request.name_len);
    filename_buffer[request.name_len] = '\0';
    request.name = filename_buffer;

    // Switch to new directory to load the file
    paging_use_page_directory(new_pd);

    // Load executable from file system
    uint32_t res_code = read(request);

    if(!!res_code){
        retcode = PROCESS_CREATE_FAIL_FS_READ_FAILURE;
        goto exit_cleanup;
    }

    // Switch back to kernel directory
    paging_use_page_directory(current_pd);

    // Setup Context
    new_pcb->context.cpu.segment.ds = 0x20 | 0x3;
    new_pcb->context.cpu.segment.es = 0x20 | 0x3;
    new_pcb->context.cpu.segment.fs = 0x20 | 0x3;
    new_pcb->context.cpu.segment.gs = 0x20 | 0x3;
    new_pcb->context.eip = (uint32_t) request.buf;

    new_pcb->context.cpu.stack.ebp = 0xBFFFFFFC;
    new_pcb->context.cpu.stack.esp = 0xBFFFFFFC;

    new_pcb->context.page_directory_virtual_addr = new_pd;

    new_pcb->context.cs = 0x18 | 0x3;
    new_pcb->context.esp = 0xBFFFFFFC;
    new_pcb->context.ss = 0x20 | 0x3;
    
    new_pcb->context.eflags |= CPU_EFLAGS_BASE_FLAG | CPU_EFLAGS_FLAG_INTERRUPT_ENABLE;

    new_pcb->metadata.state = PROCESS_READY;
    
    retcode = new_pcb->metadata.pid;

    exit_cleanup:
        return retcode;
}

bool process_destroy(uint32_t pid) {
    for (uint32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.pid == pid) {
            
            process_manager_state.active_process_count--;
            process_manager_state._process_used[i] = false;

            for (uint8_t j = 0; j < PROCESS_PAGE_FRAME_COUNT_MAX; j++) {
                if (_process_list[i].memory.virtual_addr_used[j] != 0) {
                    
                    paging_free_user_page_frame(
                        _process_list[i].context.page_directory_virtual_addr, 
                        _process_list[i].memory.virtual_addr_used[j]
                    );
                }
            }

            for (uint32_t j = 0; j < PROCESS_COUNT_MAX; j++) {
                if (process_manager_state._process_used[j] &&
                    _process_list[j].metadata.state == PROCESS_BLOCKED &&
                    _process_list[j].metadata.wait_pid_dependency == pid) {
                    _process_list[j].metadata.state = PROCESS_READY;
                }
            }

            paging_free_page_directory(_process_list[i].context.page_directory_virtual_addr);

            memset(&_process_list[i], 0x0, sizeof(struct ProcessControlBlock));

            return true;
        }
    }
    return false;
}

uint32_t process_list_get_inactive_index() {
    for (uint32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (!process_manager_state._process_used[i])
            return i;
    }
    return -1;
}

uint32_t process_generate_new_pid(){
    uint32_t pid = process_list_get_inactive_index();
    return pid;
}

uint32_t ceil_div(uint32_t a, uint32_t b){
    uint32_t c = !!(a % b);
    return (a / b) + c;
}

void process_exit(int status) {
    (void) status;
    struct ProcessControlBlock* current_pcb = process_get_current_running_pcb_pointer();

    if (current_pcb == NULL) {
        return; 
    }

    process_destroy(current_pcb->metadata.pid);

    scheduler_switch_to_next_process(); 
    
    while(1); 
}

int32_t process_list_info(struct ProcessMetadata* buf, int max_count) {
    int count = 0;
    
    for (int i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (count >= max_count) break;

        if (process_manager_state._process_used[i]) {
            buf[count] = _process_list[i].metadata;
            count++;
        }
    }
    return count;
}

void process_wait(uint32_t target_pid) {
    // 1. Get the current process (The Shell)
    struct ProcessControlBlock *current = process_get_current_running_pcb_pointer();

    // 2. Mark it as BLOCKED
    current->metadata.state = PROCESS_BLOCKED;

    // 3. Set the dependency
    current->metadata.wait_pid_dependency = target_pid;

    // 4. Important: The Scheduler will swap this process out
    // on the next Timer Interrupt because state != READY.
}