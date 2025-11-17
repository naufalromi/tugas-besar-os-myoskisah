#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/memory/paging.h"

// __attribute__((aligned(0x1000))) struct PageDirectory _paging_kernel_page_directory = {
//     .table = {
//         [0] = {
//             .flag.present_bit       = 1,
//             .flag.write_bit         = 1,
//             .flag.use_pagesize_4_mb = 1,
//             .lower_address          = 0,
//         },
//         [0x300] = {
//             .flag.present_bit       = 1,
//             .flag.write_bit         = 1,
//             .flag.use_pagesize_4_mb = 1,
//             .lower_address          = 0,
//         },
//     }
// };

// static struct PageManagerState page_manager_state = {
//     .page_frame_map = {
//         [0]                            = true,
//         [1 ... PAGE_FRAME_MAX_COUNT-1] = false
//     },
//     // TODO: Initialize page manager state properly
// };

// void update_page_directory_entry(
//     struct PageDirectory *page_dir,
//     void *physical_addr, 
//     void *virtual_addr, 
//     struct PageDirectoryEntryFlag flag
// ) {
//     uint32_t page_index = ((uint32_t) virtual_addr >> 22) & 0x3FF;
//     page_dir->table[page_index].flag          = flag;
//     page_dir->table[page_index].lower_address = ((uint32_t) physical_addr >> 22) & 0x3FF;
//     flush_single_tlb(virtual_addr);
// }

// void flush_single_tlb(void *virtual_addr) {
//     asm volatile("invlpg (%0)" : /* <Empty> */ : "b"(virtual_addr): "memory");
// }



// /* --- Memory Management --- */
// // TODO: Implement
// bool paging_allocate_check(uint32_t amount) {
//     // TODO: Check whether requested amount is available
//     uint32_t frames_needed = (amount + PAGE_FRAME_SIZE - 1) / PAGE_FRAME_SIZE;
//     return (frames_needed <= page_manager_state.free_page_frame_count);
// }


// bool paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
//     /**
//      * TODO: Find free physical frame and map virtual frame into it
//      * - Find free physical frame in page_manager_state.page_frame_map[] using any strategies
//      * - Mark page_manager_state.page_frame_map[]
//      * - Update page directory with user flags:
//      *     > present bit    true
//      *     > write bit      true
//      *     > user bit       true
//      *     > pagesize 4 mb  true
//      */ 
//     uint32_t free_physical_frame_index = 0;
//     int i;
//     for (i = 0; i < PAGE_FRAME_MAX_COUNT; i++) {
//         if(!page_manager_state.page_frame_map[i]){
//             page_manager_state.page_frame_map[i] = true;
//             page_manager_state.free_page_frame_count--;
//             free_physical_frame_index = i;
//             break;
//         }
//     }

//     if(i == PAGE_FRAME_MAX_COUNT)
//         return false;

//     struct PageDirectoryEntryFlag user_flag = {
//         .present_bit = true,
//         .write_bit = true,
//         .user_supervisor_bit = true,
//         .pwt_bit = 0,
//         .pcd_bit = 0,
//         .accessed_bit = 0,
//         .dirty_bit = 0,
//         .use_pagesize_4_mb = true,
//     };

//     update_page_directory_entry(
//         page_dir,
//         (void *) (free_physical_frame_index * PAGE_FRAME_SIZE),
//         virtual_addr,
//         user_flag
//     );

//     return true;
// }

// bool paging_free_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
//     /* 
//      * TODO: Deallocate a physical frame from respective virtual address
//      * - Use the page_dir.table values to check mapped physical frame
//      * - Remove the entry by setting it into 0
//      */
//     uint32_t page_index = ((uint32_t) virtual_addr >> 22) & 0x3FF;
//     uint32_t physical_address_index = (page_dir->table[page_index].lower_address) << 22;

//     uint32_t page_num = physical_address_index / PAGE_FRAME_SIZE;
//     if (page_manager_state.page_frame_map[page_num]){
//         page_manager_state.page_frame_map[page_num] = false;

//         struct PageDirectoryEntryFlag flag;
//         update_page_directory_entry(
//             page_dir,
//             0,
//             virtual_addr,
//             flag
//         );

//         page_manager_state.free_page_frame_count++;
//         return true;
//     }
//     return false;

//     return true;
// }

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
 * Cek apakah sejumlah memori fisik (dalam bytes) tersedia
 */
bool paging_allocate_check(uint32_t amount) {
    if (amount == 0) {
        return true;
    }
    // Hitung jumlah frame yang dibutuhkan (pembulatan ke atas)
    uint32_t frames_needed = (amount + PAGE_FRAME_SIZE - 1) / PAGE_FRAME_SIZE;
    
    return (frames_needed <= page_manager_state.free_page_frame_count);
}

/**
 * Mengalokasikan satu page frame 4MB untuk user
 */
bool paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    // 1. Cari frame fisik yang bebas (Strategi: First-Fit)
    //    Mulai dari 1, karena 0 dicadangkan untuk kernel.
    int32_t free_frame_index = -1;
    for (uint32_t i = 1; i < PAGE_FRAME_MAX_COUNT; i++) {
        if (page_manager_state.page_frame_map[i] == false) {
            free_frame_index = i;
            break;
        }
    }

    if (free_frame_index == -1) {
        return false; // Tidak ada memori fisik yang tersisa
    }

    // 2. Tandai frame sebagai terpakai
    page_manager_state.page_frame_map[free_frame_index] = true;
    page_manager_state.free_page_frame_count--;

    // 3. Hitung alamat fisik
    void* phys_addr = (void*)(free_frame_index * PAGE_FRAME_SIZE);

    // 4. Siapkan flag untuk user page (Present, Writable, User)
    struct PageDirectoryEntryFlag user_flag = {0};
    user_flag.present_bit = 1;
    user_flag.write_bit   = 1;
    user_flag.user_supervisor_bit    = 1;

    // 5. Update page directory
    update_page_directory_entry(page_dir, phys_addr, virtual_addr, user_flag);
    
    // 6. Flush TLB untuk alamat virtual ini
    flush_single_tlb(virtual_addr);

    return true;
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