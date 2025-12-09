#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/memory/paging.h"
#include "header/process/process.h"
#include "header/stdlib/string.h"

/**
 * @brief Page Directory Kernel.
 * * Didefinisikan di sini dan diekspor menggunakan 'extern' di paging.h.
 * Harus 4KB aligned.
 * * Diinisialisasi secara statis dengan dua entri penting:
 * 1. [0]   -> Identity mapping (Virtual 0x0 -> Fisik 0x0)
 * Dibutuhkan oleh kernel-entrypoint.s sebelum melompat ke higher half.
 * 2. [768] -> Higher Half mapping (Virtual 0xC0000000 -> Fisik 0x0)
 * Ini adalah alamat utama kernel setelah paging diaktifkan.
 * (0xC0000000 >> 22 = 0x300 = 768)
 * * Mapping [768] secara otomatis juga memetakan:
 * Virtual 0xC00B8000 -> Fisik 0xB8000 (untuk Framebuffer)
 * karena 0xB8000 berada dalam 4MB pertama.
 */
__attribute__((aligned(0x1000))) // 4KB alignment
struct PageDirectory _paging_kernel_page_directory = {
    .table = {
        [0] = {
            .flag = {
                .present_bit   = 1,
                .write_bit     = 1,
                .use_pagesize_4_mb = 1 // 1 = 4MB page
            },
            .lower_address = 0 // Physical address 0x0
        },
        [768] = {
            .flag = {
                .present_bit   = 1,
                .write_bit     = 1,
                .use_pagesize_4_mb = 1 // 1 = 4MB page
            },
            .lower_address = 0 // Physical address 0x0
        }
        // Semua entri lain secara otomatis diinisialisasi ke 0 (Not Present)
    }
};

/**
 * @brief State manager untuk alokasi page frame.
 * * Diinisialisasi secara statis.
 * Frame 0 (Fisik 0x0 - 0x3FFFFF) ditandai sebagai 'used' karena dicadangkan
 * untuk kernel.
 * * Sesuai spesifikasi, frame yang dapat dialokasikan dimulai dari 0x400000,
 * yaitu frame index 1.
 */
static struct PageManagerState page_manager_state = {
    .page_frame_map = {
        [0] = true, // Frame 0 (kernel) digunakan
        // Semua frame lain (1..31) diinisialisasi ke false (bebas)
    },
    .free_page_frame_count = PAGE_FRAME_MAX_COUNT - 1 // Semua kecuali frame 0
};


/**
 * Edit page directory dengan respective parameter
 */
void update_page_directory_entry(
    struct PageDirectory *page_dir,
    void *physical_addr, 
    void *virtual_addr, 
    struct PageDirectoryEntryFlag flag
) {
    uint32_t pd_index      = (uint32_t)virtual_addr >> 22;
    uint32_t phys_addr_val = (uint32_t)physical_addr;

    // Buat entri baru
    struct PageDirectoryEntry new_entry = {0};
    new_entry.flag           = flag;
    new_entry.flag.use_pagesize_4_mb = 1; // Pastikan ini 4MB page
    
    // Set alamat fisik (asumsi 32-bit)
    // "Bits 31:22 of address"
    new_entry.lower_address  = (phys_addr_val >> 22) & 0x3FF; 
    // "Bits 39:32 of address" (0 untuk 32-bit)
    new_entry.higher_address = 0; 

    // Tulis ke Page Directory
    page_dir->table[pd_index] = new_entry;
}

/**
 * Invalidate page yang contain virtual address di parameter
 */
void flush_single_tlb(void *virtual_addr) {
    // Menjalankan instruksi 'invlpg' (invalidate page)
    // untuk alamat virtual yang diberikan,
    // memaksa CPU untuk membersihkan cache TLB-nya.
    asm volatile("invlpg (%0)" : : "r"(virtual_addr) : "memory");
}


/* --- Memory Management --- */

/**
 * Cek apakah sejumlah memori fisik dalam frame tersedia
 */
bool paging_allocate_check(uint32_t amount) {
    return (amount <= page_manager_state.free_page_frame_count);
}

/**
 * Mengalokasikan satu page frame 4MB untuk user
 */
uint32_t paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    /*
     * TODO: Find free physical frame and map virtual frame into it
     * - Find free physical frame in page_manager_state.page_frame_map[] using any strategies
     * - Mark page_manager_state.page_frame_map[]
     * - Update page directory with user flags:
     *     > present bit    true
     *     > write bit      true
     *     > user bit       true
     *     > pagesize 4 mb  true
     */ 
    
    // Cari frame fisik yang bebas (Strategi: First-Fit)
    uint32_t free_physical_frame_index = 0;
    int i;
    for(i=0; i<PAGE_FRAME_MAX_COUNT; i++){
        if(!page_manager_state.page_frame_map[i]){
            page_manager_state.page_frame_map[i] = true;
            page_manager_state.free_page_frame_count--;
            free_physical_frame_index = i;
            break;
        }
    }

    // error handling no free space;
    if(i == PAGE_FRAME_MAX_COUNT)
        return -1;

    struct PageDirectoryEntryFlag user_flag = {
        .present_bit = true,
        .write_bit = true,
        .user_supervisor_bit = true,
        .pwt_bit = 0,
        .pcd_bit = 0,
        .accessed_bit = 0,
        .dirty_bit = 0,
        .use_pagesize_4_mb = true,
    };

    update_page_directory_entry(
        page_dir,
        (void *) (free_physical_frame_index * PAGE_FRAME_SIZE),
        virtual_addr,
        user_flag
    );
    
    return free_physical_frame_index;
}

/**
 * Melepaskan satu page frame 4MB
 */
bool paging_free_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    uint32_t pd_index = (uint32_t)virtual_addr >> 22;
    struct PageDirectoryEntry *entry = &page_dir->table[pd_index];

    // 1. Cek apakah page ini ada
    if (entry->flag.present_bit == 0) {
        return false; // Mencoba membebaskan sesuatu yang tidak ada
    }

    // 2. Rekonstruksi alamat fisik dari entri
    //    (Asumsi 32-bit, 'higher_address' adalah 0)
    uint32_t phys_addr = (entry->lower_address << 22);

    // 3. Hitung index frame fisik
    uint32_t frame_index = phys_addr / PAGE_FRAME_SIZE;

    // 4. Validasi (tidak boleh membebaskan kernel atau frame di luar jangkauan)
    if (frame_index == 0 || frame_index >= PAGE_FRAME_MAX_COUNT) {
        return false; // Error: Mencoba membebaskan frame kernel atau frame invalid
    }
    
    if (page_manager_state.page_frame_map[frame_index] == false) {
        // Error: state dan PD tidak sinkron
        return false; 
    }

    // 5. Bebaskan frame di bitmap
    page_manager_state.page_frame_map[frame_index] = false;
    page_manager_state.free_page_frame_count++;

    // 6. Hapus entri dari page directory (set 'present' bit ke 0)
    struct PageDirectoryEntryFlag clear_flag = {0};
    update_page_directory_entry(page_dir, 0, virtual_addr, clear_flag);
    
    // 7. Flush TLB
    flush_single_tlb(virtual_addr);

    return true;
}

__attribute__((aligned(0x1000))) static struct PageDirectory page_directory_list[PAGING_DIRECTORY_TABLE_MAX_COUNT] = {0};

static struct {
    bool page_directory_used[PAGING_DIRECTORY_TABLE_MAX_COUNT];
} page_directory_manager = {
    .page_directory_used = {false},
};

struct PageDirectory* paging_create_new_page_directory(void) {
    /*
     * TODO: Get & initialize empty page directory from page_directory_list
     * - Iterate page_directory_list[] & get unused page directory
     * - Mark selected page directory as used
     * - Create new page directory entry for kernel higher half with flag:
     *     > present bit    true
     *     > write bit      true
     *     > pagesize 4 mb  true
     *     > lower address  0
     * - Set page_directory.table[0x300] with kernel page directory entry
     * - Return the page directory address
     */ 
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++){
        if (!page_directory_manager.page_directory_used[i]) {
            page_directory_manager.page_directory_used[i] = true;
            struct PageDirectory* new_directory = &page_directory_list[i];
            struct PageDirectoryEntry new_entry = {
                .flag.present_bit = true,
                .flag.write_bit = true,
                .flag.use_pagesize_4_mb = true,
                .lower_address = 0
            };
            new_directory->table[0x300] = new_entry;
            return new_directory;
        }
    }
    return NULL;
}

bool paging_free_page_directory(struct PageDirectory *page_dir) {
    // 1. Iterate through the directory list to mark it as unused in the manager
    for (uint32_t i = 0; i < PAGING_DIRECTORY_TABLE_MAX_COUNT; i++) {
        if (&page_directory_list[i] == page_dir) {
            page_directory_manager.page_directory_used[i] = false;
            break;
        }
    }

    // 2. Iterate through the User Space entries ONLY (0 to 767)
    // IMPORTANT: Do NOT touch Kernel space (768+)
    for (uint32_t i = 0; i < 768; i++) {
        if (page_dir->table[i].flag.present_bit) {
            // We found a Page Table. We must free its physical frame.
            
            // Convert the entry's address to a physical frame index
            // (Assuming 4MB paging or standard logic)
            uint32_t phys_frame_addr = page_dir->table[i].lower_address << 22; 
            uint32_t phys_frame_idx  = phys_frame_addr / PAGE_FRAME_SIZE;

            // Tell the Page Manager this frame is free
            page_manager_state.page_frame_map[phys_frame_idx] = false;
            page_manager_state.free_page_frame_count++;

            // Clear the entry
            page_dir->table[i].flag.present_bit = 0;
        }
    }

    // 3. DO NOT use memset on the whole struct!
    // Just clearing the User entries above is enough.
    // If you memset the whole thing, you delete the Kernel mappings.

    return true;
}
struct PageDirectory* paging_get_current_page_directory_addr(void) {
    uint32_t current_page_directory_phys_addr;
    __asm__ volatile("mov %%cr3, %0" : "=r"(current_page_directory_phys_addr): /* <Empty> */);
    uint32_t virtual_addr_page_dir = current_page_directory_phys_addr + KERNEL_VIRTUAL_ADDRESS_BASE;
    return (struct PageDirectory*) virtual_addr_page_dir;
}

void paging_use_page_directory(struct PageDirectory *page_dir_virtual_addr) {
    uint32_t physical_addr_page_dir = (uint32_t) page_dir_virtual_addr;
    // Additional layer of check & mistake safety net
    if ((uint32_t) page_dir_virtual_addr > KERNEL_VIRTUAL_ADDRESS_BASE)
        physical_addr_page_dir -= KERNEL_VIRTUAL_ADDRESS_BASE;
    __asm__  volatile("mov %0, %%cr3" : /* <Empty> */ : "r"(physical_addr_page_dir): "memory");
}