#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"
#include "header/scheduler/scheduler.h"

#define USER_STACK_TOP ((void*)0xBFFFFFFC)
#define USER_STACK_PAGES 4
#define MIN(a, b) (((a) < (b)) ? (a) : (b))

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
    
    // 1. LIMIT CHECK
    if (process_manager_state.active_process_count >= PROCESS_COUNT_MAX) {
        retcode = PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;
        goto exit_cleanup;
    }

    // 2. ENTRYPOINT CHECK
    if ((uint32_t) request.buf >= KERNEL_VIRTUAL_ADDRESS_BASE) {
        retcode = PROCESS_CREATE_FAIL_INVALID_ENTRYPOINT;
        goto exit_cleanup;
    }

    // 3. MEMORY CHECK (Program + Stack)
    uint32_t program_pages_needed = ceil_div(request.buffer_size, PAGE_FRAME_SIZE);
    uint32_t total_needed = program_pages_needed + USER_STACK_PAGES;
    
    if (!paging_allocate_check(total_needed) || total_needed > PROCESS_PAGE_FRAME_COUNT_MAX) {
        retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
        goto exit_cleanup;
    }

    // 4. PROCESS SLOT
    int32_t p_index = process_list_get_inactive_index();
    if (p_index < 0) {
        retcode = PROCESS_CREATE_FAIL_MAX_PROCESS_EXCEEDED;
        goto exit_cleanup;
    }
    
    struct ProcessControlBlock *new_pcb = &(_process_list[p_index]);
    memset(new_pcb, 0x0, sizeof(struct ProcessControlBlock));
    
    // Name Copy
    memset(&new_pcb->metadata.name, 0, sizeof(new_pcb->metadata.name));
    memcpy(&new_pcb->metadata.name, request.name, MIN(sizeof(new_pcb->metadata.name) - 1, request.name_len));
    
    new_pcb->metadata.pid = process_generate_new_pid();
    new_pcb->metadata.state = PROCESS_READY;

    // 5. PAGE DIRECTORY
    struct PageDirectory* current_pd = paging_get_current_page_directory_addr();
    struct PageDirectory* new_pd = paging_create_new_page_directory();
    if (!new_pd) {
        retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
        goto exit_cleanup;
    }

    // 6. ALLOCATE MEMORY
    // Program Pages
    for (uint32_t i = 0; i < program_pages_needed; i++) {
        void* vaddr = (void*)((uint32_t)request.buf + i * PAGE_FRAME_SIZE);
        if (!paging_allocate_user_page_frame(new_pd, vaddr)) {
            retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
            goto cleanup_free_pd;
        }
        new_pcb->memory.virtual_addr_used[new_pcb->memory.page_frame_used_count++] = vaddr;
    }

    // Stack Pages
    for (uint32_t i = 0; i < USER_STACK_PAGES; i++) {
        void* vaddr = (void*)((uint32_t)USER_STACK_TOP - i * PAGE_FRAME_SIZE);
        if (!paging_allocate_user_page_frame(new_pd, vaddr)) {
            retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
            goto cleanup_free_allocated_pages;
        }
        new_pcb->memory.virtual_addr_used[new_pcb->memory.page_frame_used_count++] = vaddr;
    }
    
    // Additional memory pages for Bad Apple (32MB file buffer at 0x400000)
    void* extra_pages[] = {
        (void*)0x400000,   // 4MB
        (void*)0x800000,   // 8MB
        (void*)0xC00000,   // 12MB
        (void*)0x1000000,  // 16MB
        (void*)0x1400000,  // 20MB
        (void*)0x1800000,  // 24MB
        (void*)0x1C00000,  // 28MB
        (void*)0x2000000   // 32MB
    };
    
    for (uint32_t i = 0; i < sizeof(extra_pages) / sizeof(extra_pages[0]); i++) {
        if (!paging_allocate_user_page_frame(new_pd, extra_pages[i])) {
            retcode = PROCESS_CREATE_FAIL_NOT_ENOUGH_MEMORY;
            goto cleanup_free_allocated_pages;
        }
        new_pcb->memory.virtual_addr_used[new_pcb->memory.page_frame_used_count++] = extra_pages[i];
    }

    // 7. COMMIT SLOT
    process_manager_state._process_used[p_index] = true;
    process_manager_state.active_process_count++;

    // 8. FILE READ
    char filename_buffer[32];
    memset(filename_buffer, 0, sizeof(filename_buffer));
    memcpy(filename_buffer, request.name, MIN((size_t)request.name_len, sizeof(filename_buffer)-1));
    request.name = filename_buffer;

    // Switch to New Process Memory
    paging_use_page_directory(new_pd);

    // Read File
    uint32_t res_code = read(request);

    if(!!res_code){
        paging_use_page_directory(current_pd); 

        retcode = PROCESS_CREATE_FAIL_FS_READ_FAILURE;
        goto cleanup_free_allocated_pages;
    }

    // Switch Back (Success)
    paging_use_page_directory(current_pd);

    // 9. CONTEXT SETUP
    new_pcb->context.cpu.segment.ds = 0x20 | 0x3;
    new_pcb->context.cpu.segment.es = 0x20 | 0x3;
    new_pcb->context.cpu.segment.fs = 0x20 | 0x3;
    new_pcb->context.cpu.segment.gs = 0x20 | 0x3;
    new_pcb->context.eip = (uint32_t) request.buf;

    new_pcb->context.cpu.stack.ebp = (uint32_t)USER_STACK_TOP;
    new_pcb->context.cpu.stack.esp = (uint32_t)USER_STACK_TOP;

    new_pcb->context.page_directory_virtual_addr = new_pd;

    new_pcb->context.cs = 0x18 | 0x3;
    new_pcb->context.esp = (uint32_t)USER_STACK_TOP;
    new_pcb->context.ss = 0x20 | 0x3;
    new_pcb->context.eflags |= CPU_EFLAGS_BASE_FLAG | CPU_EFLAGS_FLAG_INTERRUPT_ENABLE;

    new_pcb->metadata.state = PROCESS_READY;
    return new_pcb->metadata.pid;

    // --- CLEANUP ---
    cleanup_free_allocated_pages:
        for (uint8_t j = 0; j < new_pcb->memory.page_frame_used_count; j++) {
            if (new_pcb->memory.virtual_addr_used[j] != 0) {
                paging_free_user_page_frame(new_pd, new_pcb->memory.virtual_addr_used[j]);
                new_pcb->memory.virtual_addr_used[j] = 0;
            }
        }
        new_pcb->memory.page_frame_used_count = 0;

    cleanup_free_pd:
        paging_free_page_directory(new_pd);
        
        // Unmark the slot if we failed AFTER committing it
        if (process_manager_state._process_used[p_index]) {
            process_manager_state._process_used[p_index] = false;
            process_manager_state.active_process_count--;
        }

    exit_cleanup:
        return retcode;
}

bool process_destroy(uint32_t pid) {
    for (uint32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
        if (_process_list[i].metadata.pid == pid) {
            
            process_manager_state.active_process_count--;
            process_manager_state._process_used[i] = false;
            _process_list[i].metadata.state = PROCESS_TERMINATED;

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

int32_t process_list_get_inactive_index() {
    for (int32_t i = 0; i < PROCESS_COUNT_MAX; i++) {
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
    struct ProcessControlBlock *current = process_get_current_running_pcb_pointer();
    current->metadata.state = PROCESS_BLOCKED;
    current->metadata.wait_pid_dependency = target_pid;
}