/*
 * M34 test-only UEFI Secure Boot bootstrap.
 *
 * OVMF's default variable store starts in SetupMode.  This application is
 * launched as \EFI\BOOT\BOOTX64.EFI from the test ISO, enrolls the generated
 * test certificate into PK, KEK, and db using signed EFI variable updates, and
 * then chainloads a signed Limine through LoadImage()/StartImage().  The
 * firmware's Security2 protocol therefore verifies Limine's Authenticode
 * signature before it runs.
 *
 * This is a test harness, not a general-purpose key enrollment tool.  It only
 * reads files from the volume it was loaded from, writes the three variables
 * once, and has no interactive UI.
 */

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned long long uint64_t;
typedef uint64_t UINTN;
typedef uint16_t CHAR16;
typedef uint8_t BOOLEAN;
typedef uint64_t EFI_STATUS;
typedef void *EFI_HANDLE;

#define EFIAPI __attribute__((ms_abi))

#define EFI_SUCCESS 0ull
#define EFI_BUFFER_TOO_SMALL 0x8000000000000005ull
#define EFI_NOT_FOUND 0x800000000000000Eull
#define EFI_SECURITY_VIOLATION 0x800000000000001Aull

#define EFI_VARIABLE_NON_VOLATILE 0x00000001u
#define EFI_VARIABLE_BOOTSERVICE_ACCESS 0x00000002u
#define EFI_VARIABLE_RUNTIME_ACCESS 0x00000004u
#define EFI_VARIABLE_TIME_BASED_AUTHENTICATED_WRITE_ACCESS 0x00000020u

#define EFI_FILE_MODE_READ 0x0000000000000001ull
#define EFI_LOADER_DATA 2u

#define FILE_BUFFER_SIZE (8ull * 1024ull * 1024ull)

typedef struct {
    uint32_t data1;
    uint16_t data2;
    uint16_t data3;
    uint8_t data4[8];
} EFI_GUID;

typedef struct {
    uint64_t signature;
    uint32_t revision;
    uint32_t header_size;
    uint32_t crc32;
    uint32_t reserved;
} EFI_TABLE_HEADER;

typedef struct {
    EFI_TABLE_HEADER hdr;
    void *get_time;
    void *set_time;
    void *get_wakeup_time;
    void *set_wakeup_time;
    void *set_virtual_address_map;
    void *convert_pointer;
    EFI_STATUS (EFIAPI *get_variable)(CHAR16 *name, EFI_GUID *guid,
                                      uint32_t *attributes, UINTN *data_size,
                                      void *data);
    void *get_next_variable_name;
    EFI_STATUS (EFIAPI *set_variable)(CHAR16 *name, EFI_GUID *guid,
                                      uint32_t attributes, UINTN data_size,
                                      void *data);
    void *get_next_high_monotonic_count;
    void *reset_system;
    void *update_capsule;
    void *query_capsule_capabilities;
    void *query_variable_info;
} EFI_RUNTIME_SERVICES;

typedef struct {
    EFI_TABLE_HEADER hdr;
    void *raise_tpl;
    void *restore_tpl;
    void *allocate_pages;
    void *free_pages;
    void *get_memory_map;
    EFI_STATUS (EFIAPI *allocate_pool)(uint32_t pool_type, UINTN size,
                                       void **buffer);
    EFI_STATUS (EFIAPI *free_pool)(void *buffer);
    void *create_event;
    void *set_timer;
    void *wait_for_event;
    void *signal_event;
    void *close_event;
    void *check_event;
    void *install_protocol_interface;
    void *reinstall_protocol_interface;
    void *uninstall_protocol_interface;
    EFI_STATUS (EFIAPI *handle_protocol)(EFI_HANDLE handle, EFI_GUID *guid,
                                         void **interface);
    void *reserved;
    void *register_protocol_notify;
    void *locate_handle;
    void *locate_device_path;
    void *install_configuration_table;
    EFI_STATUS (EFIAPI *load_image)(BOOLEAN boot_policy,
                                    EFI_HANDLE parent_image_handle,
                                    void *device_path, void *source_buffer,
                                    UINTN source_size,
                                    EFI_HANDLE *image_handle);
    EFI_STATUS (EFIAPI *start_image)(EFI_HANDLE image_handle,
                                     UINTN *exit_data_size,
                                     CHAR16 **exit_data);
    void *exit;
    void *unload_image;
    void *exit_boot_services;
    void *get_next_monotonic_count;
    void *stall;
    void *set_watchdog_timer;
    void *connect_controller;
    void *disconnect_controller;
    void *open_protocol;
    void *close_protocol;
    void *open_protocol_information;
    void *protocols_per_handle;
    EFI_STATUS (EFIAPI *locate_handle_buffer)(uint32_t search_type,
                                              EFI_GUID *protocol,
                                              void *search_key,
                                              UINTN *no_handles,
                                              EFI_HANDLE **buffer);
    void *locate_protocol;
    void *install_multiple_protocol_interfaces;
    void *uninstall_multiple_protocol_interfaces;
    void *calculate_crc32;
    void *copy_mem;
    void *set_mem;
    void *create_event_ex;
} EFI_BOOT_SERVICES;

typedef struct {
    EFI_TABLE_HEADER hdr;
    CHAR16 *firmware_vendor;
    uint32_t firmware_revision;
    uint32_t padding;
    EFI_HANDLE console_in_handle;
    void *con_in;
    EFI_HANDLE console_out_handle;
    void *con_out;
    EFI_HANDLE standard_error_handle;
    void *std_err;
    EFI_RUNTIME_SERVICES *runtime_services;
    EFI_BOOT_SERVICES *boot_services;
    UINTN number_of_table_entries;
    void *configuration_table;
} EFI_SYSTEM_TABLE;

typedef struct {
    EFI_STATUS (EFIAPI *reset)(void *this, BOOLEAN extended_verification);
    EFI_STATUS (EFIAPI *output_string)(void *this, CHAR16 *string);
} EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;

typedef struct efi_file_protocol EFI_FILE_PROTOCOL;
struct efi_file_protocol {
    uint64_t revision;
    EFI_STATUS (EFIAPI *open)(EFI_FILE_PROTOCOL *this,
                              EFI_FILE_PROTOCOL **new_handle,
                              CHAR16 *file_name, uint64_t open_mode,
                              uint64_t attributes);
    EFI_STATUS (EFIAPI *close)(EFI_FILE_PROTOCOL *this);
    EFI_STATUS (EFIAPI *delete)(EFI_FILE_PROTOCOL *this);
    EFI_STATUS (EFIAPI *read)(EFI_FILE_PROTOCOL *this, UINTN *buffer_size,
                              void *buffer);
    EFI_STATUS (EFIAPI *write)(EFI_FILE_PROTOCOL *this, UINTN *buffer_size,
                               void *buffer);
    EFI_STATUS (EFIAPI *get_position)(EFI_FILE_PROTOCOL *this,
                                      uint64_t *position);
    EFI_STATUS (EFIAPI *set_position)(EFI_FILE_PROTOCOL *this,
                                      uint64_t position);
    void *get_info;
    void *set_info;
    void *flush;
};

typedef struct {
    uint64_t revision;
    EFI_STATUS (EFIAPI *open_volume)(void *this,
                                     EFI_FILE_PROTOCOL **root);
} EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;

static EFI_GUID simple_file_system_guid = {
    0x964E5B22u, 0x6459u, 0x11D2u,
    {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B},
};

static EFI_GUID global_variable_guid = {
    0x8BE4DF61u, 0x93CAu, 0x11D2u,
    {0xAA, 0x0D, 0x00, 0xE0, 0x98, 0x03, 0x2B, 0x8C},
};

static EFI_GUID image_security_database_guid = {
    0xD719B2CBu, 0x3D3Au, 0x4596u,
    {0xA3, 0xBC, 0xDA, 0xD0, 0x0E, 0x67, 0x65, 0x6F},
};

static CHAR16 name_pk[] = {'P', 'K', 0};
static CHAR16 name_kek[] = {'K', 'E', 'K', 0};
static CHAR16 name_db[] = {'d', 'b', 0};
static CHAR16 name_setup_mode[] = {'S', 'e', 't', 'u', 'p', 'M', 'o', 'd', 'e', 0};
static CHAR16 name_secure_boot[] = {'S', 'e', 'c', 'u', 'r', 'e', 'B', 'o', 'o', 't', 0};

static CHAR16 limine_path[] = {
    '\\', 'E', 'F', 'I', '\\', 'B', 'O', 'O', 'T', '\\',
    'l', 'i', 'm', 'i', 'n', 'e', '.', 'e', 'f', 'i', 0,
};
static CHAR16 pk_path[] = {
    '\\', 'E', 'F', 'I', '\\', 'B', 'O', 'O', 'T', '\\',
    'P', 'K', '.', 'a', 'u', 't', 'h', 0,
};
static CHAR16 kek_path[] = {
    '\\', 'E', 'F', 'I', '\\', 'B', 'O', 'O', 'T', '\\',
    'K', 'E', 'K', '.', 'a', 'u', 't', 'h', 0,
};
static CHAR16 db_path[] = {
    '\\', 'E', 'F', 'I', '\\', 'B', 'O', 'O', 'T', '\\',
    'd', 'b', '.', 'a', 'u', 't', 'h', 0,
};

static void zero_memory(void *buffer, UINTN size)
{
    uint8_t *bytes = (uint8_t *)buffer;

    while (size-- != 0) {
        *bytes++ = 0;
    }
}

static void print(EFI_SYSTEM_TABLE *system_table, const CHAR16 *string)
{
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *output =
        (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *)system_table->con_out;

    if (output != (void *)0 && output->output_string != (void *)0) {
        (void)output->output_string(output, (CHAR16 *)string);
    }
}

static void print_hex(EFI_SYSTEM_TABLE *system_table, uint64_t value)
{
    static const CHAR16 digits[] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'a', 'b', 'c', 'd', 'e', 'f',
    };
    CHAR16 text[19];
    unsigned int index;

    text[0] = '0';
    text[1] = 'x';
    for (index = 0; index < 16; index++) {
        unsigned int shift = (15u - index) * 4u;

        text[2 + index] = digits[(value >> shift) & 0xfu];
    }
    text[18] = 0;
    print(system_table, text);
}

static void report_failure(EFI_SYSTEM_TABLE *system_table, const CHAR16 *what,
                           EFI_STATUS status)
{
    print(system_table, what);
    print(system_table, (CHAR16 *)L": ");
    print_hex(system_table, status);
    print(system_table, (CHAR16 *)L"\r\n");
}

static EFI_STATUS find_volume(EFI_SYSTEM_TABLE *system_table,
                              EFI_FILE_PROTOCOL **root_out)
{
    EFI_BOOT_SERVICES *boot_services = system_table->boot_services;
    EFI_HANDLE *handles = (void *)0;
    UINTN handle_count = 0;
    EFI_STATUS status;
    UINTN index;

    status = boot_services->locate_handle_buffer(2,
                                                 &simple_file_system_guid,
                                                 (void *)0, &handle_count,
                                                 &handles);
    if (status != EFI_SUCCESS) {
        return status;
    }

    for (index = 0; index < handle_count; index++) {
        EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *file_system = (void *)0;
        EFI_FILE_PROTOCOL *root = (void *)0;
        EFI_FILE_PROTOCOL *probe = (void *)0;

        status = boot_services->handle_protocol(handles[index],
                                                &simple_file_system_guid,
                                                (void **)&file_system);
        if (status != EFI_SUCCESS || file_system == (void *)0) {
            continue;
        }
        status = file_system->open_volume(file_system, &root);
        if (status != EFI_SUCCESS) {
            continue;
        }
        status = root->open(root, &probe, limine_path, EFI_FILE_MODE_READ, 0);
        if (status == EFI_SUCCESS) {
            (void)probe->close(probe);
            *root_out = root;
            boot_services->free_pool(handles);
            return EFI_SUCCESS;
        }
        (void)root->close(root);
    }

    boot_services->free_pool(handles);
    return EFI_NOT_FOUND;
}

static EFI_STATUS read_file(EFI_FILE_PROTOCOL *root, CHAR16 *path,
                            void *buffer, UINTN capacity, UINTN *size_out)
{
    EFI_FILE_PROTOCOL *file = (void *)0;
    EFI_STATUS status;
    UINTN total = 0;

    status = root->open(root, &file, path, EFI_FILE_MODE_READ, 0);
    if (status != EFI_SUCCESS) {
        return status;
    }

    for (;;) {
        UINTN chunk = capacity - total;

        if (chunk == 0) {
            status = EFI_BUFFER_TOO_SMALL;
            break;
        }
        status = file->read(file, &chunk, (uint8_t *)buffer + total);
        if (status != EFI_SUCCESS) {
            break;
        }
        if (chunk == 0) {
            break;
        }
        total += chunk;
    }
    (void)file->close(file);
    if (status == EFI_SUCCESS) {
        *size_out = total;
    }
    return status;
}

static EFI_STATUS read_u8_variable(EFI_SYSTEM_TABLE *system_table,
                                   CHAR16 *name, uint8_t *value)
{
    uint8_t data[8];
    UINTN size = sizeof(data);
    uint32_t attributes = 0;
    EFI_STATUS status;

    zero_memory(data, sizeof(data));
    status = system_table->runtime_services->get_variable(
        name, &global_variable_guid, &attributes, &size, data);
    if (status != EFI_SUCCESS || size < 1) {
        return status != EFI_SUCCESS ? status : EFI_NOT_FOUND;
    }
    *value = data[0];
    return EFI_SUCCESS;
}

static EFI_STATUS enroll_variable(EFI_SYSTEM_TABLE *system_table, CHAR16 *name,
                                  EFI_GUID *guid, void *data, UINTN size)
{
    uint32_t attributes = EFI_VARIABLE_NON_VOLATILE |
                          EFI_VARIABLE_BOOTSERVICE_ACCESS |
                          EFI_VARIABLE_RUNTIME_ACCESS |
                          EFI_VARIABLE_TIME_BASED_AUTHENTICATED_WRITE_ACCESS;

    return system_table->runtime_services->set_variable(
        name, guid, attributes, size, data);
}

static EFI_STATUS boot_limine(EFI_SYSTEM_TABLE *system_table,
                              EFI_HANDLE image_handle,
                              EFI_FILE_PROTOCOL *root)
{
    EFI_BOOT_SERVICES *boot_services = system_table->boot_services;
    void *limine = (void *)0;
    UINTN limine_size = 0;
    EFI_HANDLE limine_handle = (void *)0;
    EFI_STATUS status;

    status = boot_services->allocate_pool(EFI_LOADER_DATA, FILE_BUFFER_SIZE,
                                          &limine);
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: allocate limine",
                       status);
        return status;
    }
    status = read_file(root, limine_path, limine, FILE_BUFFER_SIZE,
                       &limine_size);
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: read limine",
                       status);
        return status;
    }
    print(system_table, (CHAR16 *)L"bootstrap: limine bytes=");
    print_hex(system_table, limine_size);
    print(system_table, (CHAR16 *)L"\r\n");

    /*
     * BootPolicy=TRUE requests the firmware's normal boot-path security
     * policy.  SourceBuffer is non-NULL and DevicePath is NULL, so EDK2's
     * DxeImageVerificationLib treats the image as IMAGE_UNKNOWN and applies
     * DENY_EXECUTE_ON_SECURITY_VIOLATION after verifying the Authenticode
     * signature against db.
     */
    status = boot_services->load_image(1, image_handle, (void *)0, limine,
                                       limine_size, &limine_handle);
    if (status != EFI_SUCCESS) {
        report_failure(system_table,
                       (CHAR16 *)L"bootstrap: LoadImage limine", status);
        return status;
    }

    print(system_table, (CHAR16 *)L"bootstrap: starting signed limine\r\n");
    status = boot_services->start_image(limine_handle, (void *)0,
                                        (void *)0);
    report_failure(system_table, (CHAR16 *)L"bootstrap: StartImage returned",
                   status);
    return status;
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle,
                           EFI_SYSTEM_TABLE *system_table)
{
    EFI_BOOT_SERVICES *boot_services = system_table->boot_services;
    EFI_FILE_PROTOCOL *root = (void *)0;
    void *pk = (void *)0;
    void *kek = (void *)0;
    void *db = (void *)0;
    UINTN pk_size = 0;
    UINTN kek_size = 0;
    UINTN db_size = 0;
    uint8_t setup_mode = 0;
    uint8_t secure_boot = 0;
    EFI_STATUS status;

    print(system_table, (CHAR16 *)L"bootstrap: M34 enroll/chainload\r\n");

    /*
     * EDK2's Boot Manager launches an El Torito application through a
     * synthetic device path.  HandleProtocol(LoadedImage->DeviceHandle,
     * SimpleFileSystem) can return EFI_UNSUPPORTED for that handle, so probe
     * every SimpleFileSystem handle for the volume containing this app.
     */
    status = find_volume(system_table, &root);
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: find volume",
                       status);
        return status;
    }

    status = boot_services->allocate_pool(EFI_LOADER_DATA, FILE_BUFFER_SIZE,
                                          &pk);
    if (status == EFI_SUCCESS) {
        status = boot_services->allocate_pool(EFI_LOADER_DATA,
                                              FILE_BUFFER_SIZE, &kek);
    }
    if (status == EFI_SUCCESS) {
        status = boot_services->allocate_pool(EFI_LOADER_DATA,
                                              FILE_BUFFER_SIZE, &db);
    }
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: allocate auth",
                       status);
        return status;
    }

    status = read_file(root, pk_path, pk, FILE_BUFFER_SIZE, &pk_size);
    if (status == EFI_SUCCESS) {
        status = read_file(root, kek_path, kek, FILE_BUFFER_SIZE, &kek_size);
    }
    if (status == EFI_SUCCESS) {
        status = read_file(root, db_path, db, FILE_BUFFER_SIZE, &db_size);
    }
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: read auth", status);
        return status;
    }
    print(system_table, (CHAR16 *)L"bootstrap: enrolling test PK/KEK/db\r\n");

    /*
     * Enroll db and KEK while the platform is still in SetupMode, then enroll
     * PK last: PK enrollment is what flips SetupMode to 0 and SecureBoot to 1.
     * This ordering avoids a firmware-specific authenticated db update while
     * the platform is already in UserMode.
     */
    status = enroll_variable(system_table, name_db,
                             &image_security_database_guid,
                             db, db_size);
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: enroll db", status);
        return status;
    }
    status = enroll_variable(system_table, name_kek,
                             &global_variable_guid, kek, kek_size);
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: enroll KEK",
                       status);
        return status;
    }
    status = enroll_variable(system_table, name_pk,
                             &global_variable_guid, pk, pk_size);
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: enroll PK", status);
        return status;
    }

    status = read_u8_variable(system_table, name_setup_mode, &setup_mode);
    if (status == EFI_SUCCESS) {
        status = read_u8_variable(system_table, name_secure_boot,
                                  &secure_boot);
    }
    if (status != EFI_SUCCESS) {
        report_failure(system_table, (CHAR16 *)L"bootstrap: read state",
                       status);
        return status;
    }
    print(system_table, (CHAR16 *)L"bootstrap: SetupMode=");
    print_hex(system_table, setup_mode);
    print(system_table, (CHAR16 *)L" SecureBoot=");
    print_hex(system_table, secure_boot);
    print(system_table, (CHAR16 *)L"\r\n");
    if (setup_mode != 0 || secure_boot != 1) {
        print(system_table,
              (CHAR16 *)L"bootstrap: enrollment did not activate Secure Boot\r\n");
        return EFI_SECURITY_VIOLATION;
    }

    return boot_limine(system_table, image_handle, root);
}
