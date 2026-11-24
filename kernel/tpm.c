#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>
#include <uapi/attest.h>
#include <uapi/syscall.h>

#include <kernel/acpi.h>
#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/build_info.h>
#include <kernel/compiler.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/module.h>
#include <kernel/module_signature.h>
#include <kernel/paging.h>
#include <kernel/printf.h>
#include <kernel/secureboot.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/tpm.h>

/* TPM 2.0 command/response constants. */
#define TPM2_ST_NO_SESSIONS 0x8001u
#define TPM2_ST_SESSIONS 0x8002u
#define TPM2_RS_PW 0x40000009u
#define TPM2_CC_STARTUP 0x00000144u
#define TPM2_CC_SELFTEST 0x00000143u
#define TPM2_CC_PCR_READ 0x0000017eu
#define TPM2_CC_PCR_EXTEND 0x00000182u
#define TPM2_CC_CREATE_PRIMARY 0x00000131u
#define TPM2_CC_CREATE 0x00000153u
#define TPM2_CC_LOAD 0x00000157u
#define TPM2_CC_UNSEAL 0x0000015eu
#define TPM2_CC_FLUSH_CONTEXT 0x00000165u
#define TPM2_CC_START_AUTH_SESSION 0x00000176u
#define TPM2_CC_POLICY_PCR 0x0000017fu
#define TPM2_CC_GET_RANDOM 0x0000017bu
#define TPM2_CC_QUOTE 0x00000158u
#define TPM2_SU_CLEAR 0x0000u
#define TPM2_RC_SUCCESS 0u
#define TPM2_RC_INITIALIZE 0x100u
#define TPM2_ALG_SHA256 0x000bu
#define TPM2_ALG_ECC 0x0023u
#define TPM2_ALG_KEYEDHASH 0x0008u
#define TPM2_ALG_AES 0x0006u
#define TPM2_ALG_CFB 0x0043u
#define TPM2_ALG_ECDSA 0x0018u
#define TPM2_ALG_NULL 0x0010u
#define TPM2_ECC_NIST_P256 0x0003u
#define TPM2_RH_OWNER 0x40000001u
#define TPM2_RH_NULL 0x40000007u
#define TPM2_RH_ENDORSEMENT 0x4000000bu
#define TPM2_SE_POLICY 0x01u
#define TPM2_ST_ATTEST_QUOTE 0x8018u
#define TPM_GENERATED_VALUE 0xff544347u
#define TPM2_AK_ATTRIBUTES 0x00050072u
#define TPM2_AK_PUBLIC_SIZE 24u
#define TPM2_QUOTE_SELECTION_SIZE \
    (4u + 2u + 1u + TPM2_POLICY_SELECT_SIZE)
#define TPM2_PCR_BOOT_AUTH 8u
#define TPM2_PCR_LOADED_IMAGES 9u
#define TPM2_PCR_KERNEL 10u
#define TPM2_PCR_TEST 16u
#define TPM2_PCR_SECUREBOOT 7u
#define TPM2_HEADER_SIZE 10u
#define TPM2_MAX_COMMAND 512u
#define TPM2_MAX_RESPONSE 1024u
#define TPM2_MAX_COMMAND_BUFFER (1024u * 1024u)
#define TPM2_MAX_RESPONSE_BUFFER (1024u * 1024u)
#define TPM2_SEALED_BLOB_MAGIC 0x54534231u /* "TSB1" */
#define TPM2_SEALED_BLOB_VERSION 1u
#define TPM2_SEALED_BLOB_HEADER_SIZE 12u
#define TPM2_POLICY_SELECT_SIZE 3u
#define TPM2_POLICY_SELECTION_SIZE \
    (4u + 2u + 1u + TPM2_POLICY_SELECT_SIZE)
#define TPM2_POLICY_DIGEST_INPUT_SIZE \
    (TPM_PCR_DIGEST_SIZE + 4u + TPM2_POLICY_SELECTION_SIZE + \
     TPM_PCR_DIGEST_SIZE)

/* TCG PC Client event-log records. */
#define TCG_EV_NO_ACTION 0x00000003u
#define TCG_SHA256_SIZE 32u
#define TCG_MAX_ALGORITHMS 16u
#define TCG_LOG_SPEC_SIGNATURE "Spec ID Event03"
#define TCG_LOG_SPEC_SIGNATURE_SIZE 16u
#define TCG_EVENT_LOG_FORMAT_TCG2 2u

/* TCG ACPI TPM2 start method: command-response buffer (CRB). */
#define ACPI_TPM2_START_METHOD_CRB 7u
#define ACPI_TPM2_MIN_LENGTH 52u
#define ACPI_PHYSICAL_LIMIT 0x100000000ull

/* CRB head registers, relative to control_address - 0x40. */
#define CRB_HEAD_SIZE 0x40u
#define CRB_REG_LOC_STATE 0x00u
#define CRB_REG_LOC_CTRL 0x08u
#define CRB_REG_INTF_ID 0x30u
#define CRB_REG_INTF_ID2 0x34u

/* CRB tail registers, relative to control_address. */
#define CRB_CTRL_REQ 0x00u
#define CRB_CTRL_STS 0x04u
#define CRB_CTRL_CANCEL 0x08u
#define CRB_CTRL_START 0x0cu
#define CRB_CTRL_INT_ENABLE 0x10u
#define CRB_CTRL_INT_STS 0x14u
#define CRB_CTRL_CMD_SIZE 0x18u
#define CRB_CTRL_CMD_PA_LOW 0x1cu
#define CRB_CTRL_CMD_PA_HIGH 0x20u
#define CRB_CTRL_RSP_SIZE 0x24u
#define CRB_CTRL_RSP_PA 0x28u

#define CRB_LOC_STATE_LOC_ASSIGNED 0x00000002u
#define CRB_LOC_STATE_TPM_REG_VALID 0x00000080u
#define CRB_LOC_CTRL_REQUEST_ACCESS 0x00000001u
#define CRB_CTRL_REQ_CMD_READY 0x00000001u
#define CRB_CTRL_STS_ERROR 0x00000001u
#define CRB_CTRL_STS_TPM_IDLE 0x00000002u
#define CRB_START_INVOKE 0x00000001u
#define CRB_CANCEL_INVOKE 0x00000001u
#define CRB_INTF_IF_SELECTOR_CRB 0x00000001u
#define CRB_INTF_CAP_CRB 0x00000001u

#define TPM_POLL_MAX_SPINS 4000000u
#define TPM_POLL_TIMEOUT_TICKS 200u

#define TPM_TOKEN_PREFIX "tpm="
#define TPM_TOKEN_PREFIX_LENGTH 4u

struct tcg_pcr_event {
    uint32_t pcr_index;
    uint32_t event_type;
    uint8_t digest[20];
    uint32_t event_size;
} KERNEL_PACKED;

struct tcg_pcr_event2_head {
    uint32_t pcr_index;
    uint32_t event_type;
    uint32_t digest_count;
} KERNEL_PACKED;

struct tcg_algorithm_size {
    uint16_t algorithm_id;
    uint16_t digest_size;
} KERNEL_PACKED;

struct tcg_event_record {
    uint32_t pcr_index;
    uint32_t event_type;
    const uint8_t *sha256;
    const uint8_t *data;
    uint32_t data_size;
};

static uint8_t event_log_copy[TPM_EVENT_LOG_CAPACITY]
    __attribute__((aligned(8)));
static struct tpm_event_log_info event_log;
static struct tpm_measurement_log measurement_log;
static struct tpm_stats statistics;
static enum tpm_state detected_state = TPM_STATE_UNSUPPORTED;
static enum tpm_policy boot_policy = TPM_POLICY_AUTO;
static bool policy_present;
static bool probed;
static bool event_log_copied;

static uint64_t acpi_control_address;
static uint32_t acpi_start_method;
static uint32_t crb_cmd_size;
static uint32_t crb_rsp_size;
static volatile uint8_t *crb_head;
static volatile uint8_t *crb_tail;
static volatile uint8_t *crb_command;
static volatile uint8_t *crb_response;

static struct tcg_algorithm_size digest_sizes[TCG_MAX_ALGORITHMS];
static uint32_t digest_size_count;
static size_t event_log_records_offset;

static uint16_t read_le16(const uint8_t *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static uint32_t read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static uint64_t read_le64(const uint8_t *data)
{
    return (uint64_t)read_le32(data) |
           ((uint64_t)read_le32(data + 4) << 32);
}

static uint16_t read_be16(const uint8_t *data)
{
    return ((uint16_t)data[0] << 8) | (uint16_t)data[1];
}

static uint32_t read_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | (uint32_t)data[3];
}

static void write_be16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8);
    data[1] = (uint8_t)value;
}

static void write_be32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24);
    data[1] = (uint8_t)(value >> 16);
    data[2] = (uint8_t)(value >> 8);
    data[3] = (uint8_t)value;
}

static void memory_fence(void)
{
    __asm__ volatile("mfence" : : : "memory");
}

static uint32_t crb_head_read32(uint32_t offset)
{
    return *(volatile uint32_t *)(crb_head + offset);
}

static void crb_head_write32(uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)(crb_head + offset) = value;
}

static uint32_t crb_tail_read32(uint32_t offset)
{
    return *(volatile uint32_t *)(crb_tail + offset);
}

static void crb_tail_write32(uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)(crb_tail + offset) = value;
}

static void crb_copy_to_command(const uint8_t *source, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        crb_command[i] = source[i];
    }
}

static void crb_copy_from_response(uint8_t *destination, size_t size)
{
    for (size_t i = 0; i < size; i++) {
        destination[i] = crb_response[i];
    }
}

static bool tpm_poll_expired(uint64_t start_ticks, uint32_t *spins)
{
    (*spins)++;
    if (timer_ticks() - start_ticks >= TPM_POLL_TIMEOUT_TICKS) {
        return true;
    }
    if (*spins >= TPM_POLL_MAX_SPINS) {
        return true;
    }
    cpu_relax();
    return false;
}

static bool tpm_wait_head(uint32_t offset, uint32_t mask, uint32_t value)
{
    uint64_t start = timer_ticks();
    uint32_t spins = 0;

    while ((crb_head_read32(offset) & mask) != value) {
        if (tpm_poll_expired(start, &spins)) {
            return false;
        }
    }
    return true;
}

static bool tpm_wait_tail(uint32_t offset, uint32_t mask, uint32_t value)
{
    uint64_t start = timer_ticks();
    uint32_t spins = 0;

    while ((crb_tail_read32(offset) & mask) != value) {
        if (tpm_poll_expired(start, &spins)) {
            return false;
        }
    }
    return true;
}

static bool tpm_request_locality0(void)
{
    uint32_t state = crb_head_read32(CRB_REG_LOC_STATE);
    uint32_t required = CRB_LOC_STATE_LOC_ASSIGNED |
                        CRB_LOC_STATE_TPM_REG_VALID;

    if ((state & required) == required) {
        return true;
    }
    crb_head_write32(CRB_REG_LOC_CTRL, CRB_LOC_CTRL_REQUEST_ACCESS);
    if (!tpm_wait_head(CRB_REG_LOC_STATE, required, required)) {
        pr_error("tpm: CRB locality 0 request timed out state=0x%x", state);
        return false;
    }
    statistics.locality = true;
    return true;
}

static bool tpm_command_ready(void)
{
    uint32_t status;

    crb_tail_write32(CRB_CTRL_REQ, CRB_CTRL_REQ_CMD_READY);
    if (!tpm_wait_tail(CRB_CTRL_REQ, CRB_CTRL_REQ_CMD_READY, 0u)) {
        pr_error("tpm: CRB CMD_READY timed out");
        return false;
    }
    status = crb_tail_read32(CRB_CTRL_STS);
    if ((status & CRB_CTRL_STS_ERROR) != 0u) {
        pr_error("tpm: CRB reported an error entering ready state");
        return false;
    }
    return true;
}

/*
 * The firmware-provided command/response buffer addresses are only guaranteed
 * valid once the TPM has acknowledged CMD_READY. Re-read them before the first
 * command rather than trusting the probe-time register contents.
 */
static bool tpm_refresh_buffers(void)
{
    uint32_t cmd_pa_low = crb_tail_read32(CRB_CTRL_CMD_PA_LOW);
    uint32_t cmd_pa_high = crb_tail_read32(CRB_CTRL_CMD_PA_HIGH);
    uint64_t cmd_pa = ((uint64_t)cmd_pa_high << 32) | cmd_pa_low;
    uint64_t rsp_pa = read_le64((const uint8_t *)(crb_tail + CRB_CTRL_RSP_PA));

    crb_cmd_size = crb_tail_read32(CRB_CTRL_CMD_SIZE);
    crb_rsp_size = crb_tail_read32(CRB_CTRL_RSP_SIZE);
    if (crb_cmd_size < TPM2_HEADER_SIZE ||
        crb_cmd_size > TPM2_MAX_COMMAND_BUFFER ||
        crb_rsp_size < TPM2_HEADER_SIZE ||
        crb_rsp_size > TPM2_MAX_RESPONSE_BUFFER ||
        cmd_pa + crb_cmd_size > ACPI_PHYSICAL_LIMIT ||
        rsp_pa + crb_rsp_size > ACPI_PHYSICAL_LIMIT) {
        pr_error("tpm: CRB buffers are invalid cmd=0x%llx/%u rsp=0x%llx/%u",
                 (unsigned long long)cmd_pa, (unsigned int)crb_cmd_size,
                 (unsigned long long)rsp_pa, (unsigned int)crb_rsp_size);
        return false;
    }
    crb_command = (volatile uint8_t *)paging_phys_to_virt(cmd_pa);
    crb_response = (volatile uint8_t *)paging_phys_to_virt(rsp_pa);
    return true;
}

static int tpm_submit(const uint8_t *command, size_t command_size,
                      uint8_t *response, size_t response_capacity,
                      size_t *response_size, uint32_t *response_code)
{
    uint32_t reported_size;
    uint32_t rc;

    *response_size = 0;
    *response_code = UINT32_MAX;
    statistics.commands++;

    if (!tpm_command_ready()) {
        statistics.command_failures++;
        return -UAPI_EIO;
    }
    if (command_size < TPM2_HEADER_SIZE ||
        command_size > crb_cmd_size ||
        command_size > TPM2_MAX_COMMAND) {
        statistics.command_failures++;
        return -UAPI_EIO;
    }
    if (response_capacity < TPM2_HEADER_SIZE ||
        crb_rsp_size < TPM2_HEADER_SIZE) {
        statistics.command_failures++;
        return -UAPI_EIO;
    }

    crb_tail_write32(CRB_CTRL_CANCEL, 0u);
    crb_copy_to_command(command, command_size);
    memory_fence();
    crb_tail_write32(CRB_CTRL_CMD_SIZE, (uint32_t)command_size);
    memory_fence();
    crb_tail_write32(CRB_CTRL_START, CRB_START_INVOKE);

    if (!tpm_wait_tail(CRB_CTRL_START, CRB_START_INVOKE, 0u)) {
        statistics.command_failures++;
        return -UAPI_EIO;
    }
    if ((crb_tail_read32(CRB_CTRL_STS) & CRB_CTRL_STS_ERROR) != 0u) {
        statistics.command_failures++;
        return -UAPI_EIO;
    }

    /*
     * Read the header first. The response size is a big-endian u32 in bytes
     * 2..5 and must cover the header and fit the caller's buffer.
     */
    crb_copy_from_response(response, TPM2_HEADER_SIZE);
    reported_size = read_be32(response + 2);
    if (reported_size < TPM2_HEADER_SIZE ||
        reported_size > response_capacity ||
        reported_size > crb_rsp_size) {
        statistics.command_failures++;
        return -UAPI_EIO;
    }
    crb_copy_from_response(response, reported_size);
    rc = read_be32(response + 6);
    *response_size = reported_size;
    *response_code = rc;
    if (rc != TPM2_RC_SUCCESS && rc != TPM2_RC_INITIALIZE) {
        statistics.command_failures++;
    }
    return 0;
}

static int tpm_command(uint32_t command_code, const uint8_t *parameters,
                       size_t parameter_size, uint8_t *response,
                       size_t response_capacity, size_t *response_size,
                       uint32_t *response_code)
{
    uint8_t command[TPM2_MAX_COMMAND];
    size_t command_size = TPM2_HEADER_SIZE + parameter_size;

    if (command_size > sizeof(command)) {
        return -UAPI_EIO;
    }
    write_be16(command, TPM2_ST_NO_SESSIONS);
    write_be32(command + 2, (uint32_t)command_size);
    write_be32(command + 6, command_code);
    if (parameter_size != 0) {
        memcpy(command + TPM2_HEADER_SIZE, parameters, parameter_size);
    }
    return tpm_submit(command, command_size, response, response_capacity,
                      response_size, response_code);
}

/*
 * Send a command that needs authorization on a named entity, using an empty
 * password session (TPM_RS_PW). PCR_Extend is in the TPM2 "one auth" category:
 * without a session the TPM returns TPM_RC_AUTH_MISSING (0x125).
 */
static int tpm_command_password_session(uint32_t command_code, uint32_t handle,
                                        const uint8_t *parameters,
                                        size_t parameter_size,
                                        uint8_t *response,
                                        size_t response_capacity,
                                        size_t *response_size,
                                        uint32_t *response_code)
{
    const size_t auth_size = 9u;
    uint8_t command[TPM2_MAX_COMMAND];
    size_t position;
    size_t command_size = TPM2_HEADER_SIZE + 4u + 4u + auth_size +
                          parameter_size;

    if (command_size > sizeof(command)) {
        return -UAPI_EIO;
    }
    write_be16(command, TPM2_ST_SESSIONS);
    write_be32(command + 2, (uint32_t)command_size);
    write_be32(command + 6, command_code);
    write_be32(command + 10, handle);
    write_be32(command + 14, (uint32_t)auth_size);
    position = 18u;

    /* sessionHandle = TPM_RS_PW, nonceSize = 0, attributes = 0, hmacSize = 0 */
    write_be32(command + position, TPM2_RS_PW);
    position += 4u;
    write_be16(command + position, 0u);
    position += 2u;
    command[position++] = 0u;
    write_be16(command + position, 0u);
    position += 2u;

    if (parameter_size != 0) {
        memcpy(command + position, parameters, parameter_size);
    }
    return tpm_submit(command, command_size, response, response_capacity,
                      response_size, response_code);
}

static int tpm_command_handles(uint32_t command_code, uint32_t tag,
                               const uint32_t *handles, size_t handle_count,
                               const uint8_t *auth_area, size_t auth_size,
                               const uint8_t *parameters,
                               size_t parameter_size, uint8_t *response,
                               size_t response_capacity, size_t *response_size,
                               uint32_t *response_code)
{
    uint8_t command[TPM2_MAX_COMMAND];
    size_t position = TPM2_HEADER_SIZE;
    size_t command_size = TPM2_HEADER_SIZE + handle_count * 4u + parameter_size;

    if (tag == TPM2_ST_SESSIONS) {
        command_size += 4u + auth_size;
    }
    if (command_size > sizeof(command)) {
        return -UAPI_EIO;
    }
    write_be16(command, (uint16_t)tag);
    write_be32(command + 2, (uint32_t)command_size);
    write_be32(command + 6, command_code);
    for (size_t i = 0; i < handle_count; i++) {
        write_be32(command + position, handles[i]);
        position += 4u;
    }
    if (tag == TPM2_ST_SESSIONS) {
        write_be32(command + position, (uint32_t)auth_size);
        position += 4u;
        if (auth_size != 0u) {
            memcpy(command + position, auth_area, auth_size);
            position += auth_size;
        }
    }
    if (parameter_size != 0u) {
        memcpy(command + position, parameters, parameter_size);
        position += parameter_size;
    }
    if (position != command_size) {
        return -UAPI_EIO;
    }
    return tpm_submit(command, command_size, response, response_capacity,
                      response_size, response_code);
}

static size_t tpm_password_auth(uint8_t area[9])
{
    write_be32(area, TPM2_RS_PW);
    write_be16(area + 4, 0u);
    area[6] = 0u;
    write_be16(area + 7, 0u);
    return 9u;
}

static size_t tpm_policy_auth(uint8_t area[9], uint32_t session)
{
    write_be32(area, session);
    write_be16(area + 4, 0u);
    /* Keep the policy session alive so the TPM does not flush it early. */
    area[6] = 0x01u;
    write_be16(area + 7, 0u);
    return 9u;
}

static bool tpm_response_parameters(const uint8_t *response,
                                    size_t response_size,
                                    size_t handle_count, bool sessions,
                                    size_t *parameter_offset,
                                    size_t *parameter_size)
{
    size_t offset = TPM2_HEADER_SIZE + handle_count * 4u;

    if (response_size < offset) {
        return false;
    }
    if (sessions) {
        if (response_size < offset + 4u) {
            return false;
        }
        *parameter_size = read_be32(response + offset);
        offset += 4u;
        if (*parameter_size > response_size - offset) {
            return false;
        }
    } else {
        *parameter_size = response_size - offset;
    }
    *parameter_offset = offset;
    return true;
}

static bool tpm_read_tpm2b(const uint8_t *buffer, size_t buffer_size,
                           size_t *position, const uint8_t **data,
                           uint16_t *size)
{
    uint16_t length;

    if (*position + 2u > buffer_size) {
        return false;
    }
    length = read_be16(buffer + *position);
    *position += 2u;
    if (*position + length > buffer_size) {
        return false;
    }
    *data = buffer + *position;
    *size = length;
    *position += length;
    return true;
}

static int tpm_startup(void)
{
    uint8_t response[TPM2_MAX_RESPONSE];
    uint8_t parameters[2];
    size_t response_size;
    uint32_t rc;
    int status;

    if (!tpm_request_locality0()) {
        return -UAPI_EIO;
    }
    if (!tpm_command_ready()) {
        return -UAPI_EIO;
    }
    if (!tpm_refresh_buffers()) {
        return -UAPI_EIO;
    }

    write_be16(parameters, TPM2_SU_CLEAR);
    status = tpm_command(TPM2_CC_STARTUP, parameters, sizeof(parameters),
                         response, sizeof(response), &response_size, &rc);
    if (status != 0) {
        pr_error("tpm: Startup transport failed");
        return status;
    }
    if (rc != TPM2_RC_SUCCESS && rc != TPM2_RC_INITIALIZE) {
        pr_error("tpm: Startup failed rc=0x%x", rc);
        return -UAPI_EIO;
    }
    statistics.startups++;
    statistics.started = true;

    /* fullTest=1 asks the TPM to run its self-tests before use. */
    parameters[0] = 1u;
    status = tpm_command(TPM2_CC_SELFTEST, parameters, 1u, response,
                         sizeof(response), &response_size, &rc);
    if (status != 0) {
        pr_error("tpm: SelfTest transport failed");
        return status;
    }
    if (rc != TPM2_RC_SUCCESS && rc != TPM2_RC_INITIALIZE) {
        pr_error("tpm: SelfTest failed rc=0x%x", rc);
        return -UAPI_EIO;
    }
    statistics.selftests++;
    statistics.self_tested = true;
    return 0;
}

void tpm_probe(void)
{
    const struct acpi_table_ref *table;
    const uint8_t *bytes;
    uint64_t control_address;
    uint64_t cmd_pa;
    uint64_t rsp_pa;
    uint32_t interface_id;
    uint32_t cmd_pa_low;
    uint32_t cmd_pa_high;
    uint64_t crb_base;

    statistics.probes++;
    if (probed) {
        return;
    }
    probed = true;

    table = acpi_find_table("TPM2");
    if (table == NULL || table->header == NULL) {
        detected_state = TPM_STATE_UNSUPPORTED;
        return;
    }
    statistics.acpi_present = true;
    if (table->header->length < ACPI_TPM2_MIN_LENGTH) {
        pr_error("tpm: TPM2 table is too short (%u bytes)",
                 (unsigned int)table->header->length);
        detected_state = TPM_STATE_ERROR;
        return;
    }

    bytes = (const uint8_t *)table->header;
    control_address = read_le64(bytes + 40);
    acpi_start_method = read_le32(bytes + 48);
    acpi_control_address = control_address;

    if (acpi_start_method != ACPI_TPM2_START_METHOD_CRB) {
        pr_error("tpm: unsupported TPM2 start method %u",
                 (unsigned int)acpi_start_method);
        detected_state = TPM_STATE_ERROR;
        return;
    }
    if (control_address < CRB_HEAD_SIZE ||
        control_address >= ACPI_PHYSICAL_LIMIT ||
        ACPI_PHYSICAL_LIMIT - control_address < 0x1000u) {
        pr_error("tpm: CRB control address 0x%llx is outside the direct map",
                 (unsigned long long)control_address);
        detected_state = TPM_STATE_ERROR;
        return;
    }

    crb_base = control_address - CRB_HEAD_SIZE;
    crb_head = (volatile uint8_t *)paging_phys_to_virt(crb_base);
    crb_tail = (volatile uint8_t *)paging_phys_to_virt(control_address);
    interface_id = crb_head_read32(CRB_REG_INTF_ID);

    if ((interface_id & 0x0000000fu) != 1u ||
        (interface_id & (CRB_INTF_CAP_CRB << 14)) == 0u ||
        ((interface_id >> 17) & 0x3u) != CRB_INTF_IF_SELECTOR_CRB ||
        (crb_head_read32(CRB_REG_LOC_STATE) & CRB_LOC_STATE_TPM_REG_VALID)
            == 0u) {
        pr_error("tpm: CRB interface is not usable intf_id=0x%x",
                 (unsigned int)interface_id);
        detected_state = TPM_STATE_ERROR;
        return;
    }

    crb_cmd_size = crb_tail_read32(CRB_CTRL_CMD_SIZE);
    crb_rsp_size = crb_tail_read32(CRB_CTRL_RSP_SIZE);
    cmd_pa_low = crb_tail_read32(CRB_CTRL_CMD_PA_LOW);
    cmd_pa_high = crb_tail_read32(CRB_CTRL_CMD_PA_HIGH);
    cmd_pa = ((uint64_t)cmd_pa_high << 32) | cmd_pa_low;
    rsp_pa = read_le64((const uint8_t *)(crb_tail + CRB_CTRL_RSP_PA));

    if (crb_cmd_size < TPM2_HEADER_SIZE ||
        crb_cmd_size > TPM2_MAX_COMMAND_BUFFER ||
        crb_rsp_size < TPM2_HEADER_SIZE ||
        crb_rsp_size > TPM2_MAX_RESPONSE_BUFFER ||
        cmd_pa + crb_cmd_size > ACPI_PHYSICAL_LIMIT ||
        rsp_pa + crb_rsp_size > ACPI_PHYSICAL_LIMIT) {
        pr_error("tpm: CRB buffers are invalid cmd=0x%llx/%u rsp=0x%llx/%u",
                 (unsigned long long)cmd_pa, (unsigned int)crb_cmd_size,
                 (unsigned long long)rsp_pa, (unsigned int)crb_rsp_size);
        detected_state = TPM_STATE_ERROR;
        return;
    }

    crb_command = (volatile uint8_t *)paging_phys_to_virt(cmd_pa);
    crb_response = (volatile uint8_t *)paging_phys_to_virt(rsp_pa);
    statistics.crb_present = true;
    detected_state = TPM_STATE_READY;
    statistics.state = (uint32_t)detected_state;
}

void tpm_sha256_extend(uint8_t pcr[TPM_PCR_DIGEST_SIZE],
                       const uint8_t digest[TPM_PCR_DIGEST_SIZE])
{
    struct sha256_context context;
    uint8_t combined[TPM_PCR_DIGEST_SIZE * 2u];

    memcpy(combined, pcr, TPM_PCR_DIGEST_SIZE);
    memcpy(combined + TPM_PCR_DIGEST_SIZE, digest, TPM_PCR_DIGEST_SIZE);
    sha256_init(&context);
    sha256_update(&context, combined, sizeof(combined));
    sha256_final(&context, pcr);
}

static bool tpm_pcr_select(uint32_t index, uint8_t select[3])
{
    if (index >= 24u) {
        return false;
    }
    select[0] = 0;
    select[1] = 0;
    select[2] = 0;
    select[index / 8u] = (uint8_t)(1u << (index % 8u));
    return true;
}

int tpm_pcr_read(uint32_t index, uint8_t digest[TPM_PCR_DIGEST_SIZE])
{
    uint8_t parameters[10];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint8_t select[3];
    size_t response_size;
    size_t position;
    uint32_t rc;
    uint32_t selection_count;
    uint32_t digest_count;
    int status;

    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (digest == NULL || !tpm_pcr_select(index, select)) {
        return -UAPI_EINVAL;
    }

    memset(parameters, 0, sizeof(parameters));
    write_be32(parameters, 1u);
    write_be16(parameters + 4, TPM2_ALG_SHA256);
    parameters[6] = 3u;
    memcpy(parameters + 7, select, sizeof(select));

    status = tpm_command(TPM2_CC_PCR_READ, parameters, sizeof(parameters),
                         response, sizeof(response), &response_size, &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS) {
        return -UAPI_EIO;
    }

    /* TPM2_PCR_Read_Out: updateCounter, pcrSelectionOut, pcrValues. */
    if (response_size < TPM2_HEADER_SIZE + 4u + 4u) {
        return -UAPI_EIO;
    }
    position = TPM2_HEADER_SIZE + 4u;
    selection_count = read_be32(response + position);
    position += 4u;
    if (selection_count == 0u || selection_count > 16u) {
        return -UAPI_EIO;
    }
    for (uint32_t i = 0; i < selection_count; i++) {
        uint8_t select_size;

        if (position + 3u > response_size) {
            return -UAPI_EIO;
        }
        select_size = response[position + 2u];
        position += 3u;
        if (position + select_size > response_size) {
            return -UAPI_EIO;
        }
        position += select_size;
    }
    if (position + 4u > response_size) {
        return -UAPI_EIO;
    }
    digest_count = read_be32(response + position);
    position += 4u;
    if (digest_count == 0u || digest_count > 16u) {
        return -UAPI_EIO;
    }
    for (uint32_t i = 0; i < digest_count; i++) {
        uint16_t size;

        if (position + 2u > response_size) {
            return -UAPI_EIO;
        }
        size = read_be16(response + position);
        position += 2u;
        if (position + size > response_size) {
            return -UAPI_EIO;
        }
        if (size == TPM_PCR_DIGEST_SIZE) {
            memcpy(digest, response + position, TPM_PCR_DIGEST_SIZE);
            statistics.pcr_reads++;
            return 0;
        }
        position += size;
    }
    return -UAPI_EIO;
}

int tpm_pcr_extend(uint32_t index,
                   const uint8_t digest[TPM_PCR_DIGEST_SIZE])
{
    uint8_t parameters[4u + 2u + TPM_PCR_DIGEST_SIZE];
    uint8_t response[TPM2_MAX_RESPONSE];
    size_t response_size;
    uint32_t rc;
    int status;

    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (digest == NULL || index >= 24u) {
        return -UAPI_EINVAL;
    }

    write_be32(parameters, 1u);
    write_be16(parameters + 4, TPM2_ALG_SHA256);
    memcpy(parameters + 6, digest, TPM_PCR_DIGEST_SIZE);

    status = tpm_command_password_session(TPM2_CC_PCR_EXTEND, index,
                                          parameters, sizeof(parameters),
                                          response, sizeof(response),
                                          &response_size, &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS) {
        pr_error("tpm: PCR_Extend index=%u status=%d rc=0x%x resp_size=%u",
                 index, status, rc, (unsigned int)response_size);
        return -UAPI_EIO;
    }
    statistics.pcr_extends++;
    return 0;
}

static int tpm_seal_policy_select(enum tpm_seal_policy policy,
                                  uint8_t select[TPM2_POLICY_SELECT_SIZE])
{
    uint8_t one[TPM2_POLICY_SELECT_SIZE];

    memset(select, 0, TPM2_POLICY_SELECT_SIZE);
    if (!tpm_pcr_select(TPM2_PCR_SECUREBOOT, one)) {
        return -UAPI_EINVAL;
    }
    for (uint32_t i = 0; i < TPM2_POLICY_SELECT_SIZE; i++) {
        select[i] |= one[i];
    }
    if (policy == TPM_SEAL_POLICY_PCR7_10) {
        if (!tpm_pcr_select(TPM2_PCR_KERNEL, one)) {
            return -UAPI_EINVAL;
        }
        for (uint32_t i = 0; i < TPM2_POLICY_SELECT_SIZE; i++) {
            select[i] |= one[i];
        }
    } else if (policy != TPM_SEAL_POLICY_PCR7) {
        return -UAPI_EINVAL;
    }
    return 0;
}

static void tpm_policy_selection_bytes(
    const uint8_t select[TPM2_POLICY_SELECT_SIZE], uint8_t *out)
{
    write_be32(out, 1u);
    write_be16(out + 4, TPM2_ALG_SHA256);
    out[6] = TPM2_POLICY_SELECT_SIZE;
    memcpy(out + 7, select, TPM2_POLICY_SELECT_SIZE);
}

/*
 * PolicyPCR binds H(oldPolicy || TPM_CC_PolicyPCR || TPML_PCR_SELECTION ||
 * digest-of-selected-PCR-values). The PCR digest is itself a SHA-256 over the
 * concatenated PCR values in ascending index order. This is the same digest a
 * policy session reaches with an empty pcrDigest parameter.
 */
static int tpm_policy_values(enum tpm_seal_policy policy,
                             uint8_t select[TPM2_POLICY_SELECT_SIZE],
                             uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE],
                             uint8_t policy_digest[TPM_PCR_DIGEST_SIZE])
{
    uint8_t values[TPM_PCR_DIGEST_SIZE * 2u];
    uint8_t input[TPM2_POLICY_DIGEST_INPUT_SIZE];
    uint32_t indices[2];
    uint32_t count;
    int status;

    status = tpm_seal_policy_select(policy, select);
    if (status != 0) {
        return status;
    }
    if (policy == TPM_SEAL_POLICY_PCR7_10) {
        indices[0] = TPM2_PCR_SECUREBOOT;
        indices[1] = TPM2_PCR_KERNEL;
        count = 2u;
    } else {
        indices[0] = TPM2_PCR_SECUREBOOT;
        count = 1u;
    }
    for (uint32_t i = 0; i < count; i++) {
        status = tpm_pcr_read(indices[i],
                              values + i * TPM_PCR_DIGEST_SIZE);
        if (status != 0) {
            return status;
        }
    }
    sha256_hash(values, count * TPM_PCR_DIGEST_SIZE, pcr_digest);

    memset(input, 0, sizeof(input));
    write_be32(input + TPM_PCR_DIGEST_SIZE, TPM2_CC_POLICY_PCR);
    tpm_policy_selection_bytes(select, input + TPM_PCR_DIGEST_SIZE + 4u);
    memcpy(input + TPM_PCR_DIGEST_SIZE + 4u + TPM2_POLICY_SELECTION_SIZE,
           pcr_digest, TPM_PCR_DIGEST_SIZE);
    sha256_hash(input, sizeof(input), policy_digest);
    return 0;
}

int tpm_pcr_policy_digest(enum tpm_seal_policy policy,
                          uint8_t digest[TPM_PCR_DIGEST_SIZE])
{
    uint8_t select[TPM2_POLICY_SELECT_SIZE];
    uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE];

    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (digest == NULL) {
        return -UAPI_EINVAL;
    }
    return tpm_policy_values(policy, select, pcr_digest, digest);
}

static int tpm_create_primary(uint32_t *handle)
{
    uint8_t parameters[64];
    uint8_t auth[9];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint32_t handles[1] = {TPM2_RH_OWNER};
    size_t response_size;
    size_t position = 0;
    uint32_t rc;
    int status;

    /* TPM2B_SENSITIVE_CREATE: empty userAuth and empty data. */
    write_be16(parameters + position, 4u);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;

    /* TPM2B_PUBLIC: restricted ECC P-256 storage key under the owner seed. */
    write_be16(parameters + position, 26u);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_ECC);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_SHA256);
    position += 2u;
    write_be32(parameters + position, 0x00030072u);
    position += 4u;
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_AES);
    position += 2u;
    write_be16(parameters + position, 128u);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_CFB);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    write_be16(parameters + position, TPM2_ECC_NIST_P256);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;

    /* outsideInfo and creationPCR are empty. */
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be32(parameters + position, 0u);
    position += 4u;

    (void)tpm_password_auth(auth);
    status = tpm_command_handles(TPM2_CC_CREATE_PRIMARY, TPM2_ST_SESSIONS,
                                 handles, 1u, auth, sizeof(auth), parameters,
                                 position, response, sizeof(response),
                                 &response_size, &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS || response_size < 14u) {
        return -UAPI_EIO;
    }
    *handle = read_be32(response + TPM2_HEADER_SIZE);
    if (*handle == 0u) {
        return -UAPI_EIO;
    }
    return 0;
}

static int tpm_create_sealed(uint32_t parent,
                             const uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                             const uint8_t *data, size_t data_size,
                             uint8_t *private_blob, size_t private_capacity,
                             size_t *private_size, uint8_t *public_blob,
                             size_t public_capacity, size_t *public_size)
{
    uint8_t parameters[192];
    uint8_t auth[9];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint32_t handles[1] = {parent};
    const uint8_t *field;
    uint16_t field_size;
    size_t response_size;
    size_t parameter_offset;
    size_t parameter_size;
    size_t position = 0;
    size_t offset;
    uint32_t rc;
    int status;

    if (data_size == 0u || data_size > 128u) {
        return -UAPI_EINVAL;
    }

    /* TPM2B_SENSITIVE_CREATE with the secret as the sensitive data. */
    write_be16(parameters + position, (uint16_t)(4u + data_size));
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be16(parameters + position, (uint16_t)data_size);
    position += 2u;
    memcpy(parameters + position, data, data_size);
    position += data_size;

    /* TPM2B_PUBLIC: sealed KEYEDHASH object requiring the PCR policy. */
    write_be16(parameters + position, 46u);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_KEYEDHASH);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_SHA256);
    position += 2u;
    write_be32(parameters + position, 0x00000492u);
    position += 4u;
    write_be16(parameters + position, TPM_PCR_DIGEST_SIZE);
    position += 2u;
    memcpy(parameters + position, policy_digest, TPM_PCR_DIGEST_SIZE);
    position += TPM_PCR_DIGEST_SIZE;
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;

    write_be16(parameters + position, 0u);
    position += 2u;
    write_be32(parameters + position, 0u);
    position += 4u;

    (void)tpm_password_auth(auth);
    status = tpm_command_handles(TPM2_CC_CREATE, TPM2_ST_SESSIONS, handles,
                                 1u, auth, sizeof(auth), parameters, position,
                                 response, sizeof(response), &response_size,
                                 &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS) {
        return -UAPI_EIO;
    }
    if (!tpm_response_parameters(response, response_size, 0u, true,
                                 &parameter_offset, &parameter_size)) {
        return -UAPI_EIO;
    }
    offset = parameter_offset;
    if (!tpm_read_tpm2b(response, parameter_offset + parameter_size, &offset,
                        &field, &field_size) ||
        field_size > private_capacity || field_size == 0u) {
        return -UAPI_EIO;
    }
    memcpy(private_blob, field, field_size);
    *private_size = field_size;
    if (!tpm_read_tpm2b(response, parameter_offset + parameter_size, &offset,
                        &field, &field_size) ||
        field_size > public_capacity || field_size == 0u) {
        return -UAPI_EIO;
    }
    memcpy(public_blob, field, field_size);
    *public_size = field_size;
    return 0;
}

static int tpm_load_sealed(uint32_t parent, const uint8_t *private_blob,
                           size_t private_size, const uint8_t *public_blob,
                           size_t public_size, uint32_t *object)
{
    uint8_t parameters[TPM_SEALED_BLOB_MAX];
    uint8_t auth[9];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint32_t handles[1] = {parent};
    size_t response_size;
    size_t position = 0;
    uint32_t rc;
    int status;

    if (private_size > 0xffffu || public_size > 0xffffu ||
        4u + private_size + public_size > sizeof(parameters)) {
        return -UAPI_EINVAL;
    }
    write_be16(parameters + position, (uint16_t)private_size);
    position += 2u;
    memcpy(parameters + position, private_blob, private_size);
    position += private_size;
    write_be16(parameters + position, (uint16_t)public_size);
    position += 2u;
    memcpy(parameters + position, public_blob, public_size);
    position += public_size;

    (void)tpm_password_auth(auth);
    status = tpm_command_handles(TPM2_CC_LOAD, TPM2_ST_SESSIONS, handles, 1u,
                                 auth, sizeof(auth), parameters, position,
                                 response, sizeof(response), &response_size,
                                 &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS || response_size < 14u) {
        return -UAPI_EIO;
    }
    *object = read_be32(response + TPM2_HEADER_SIZE);
    if (*object == 0u) {
        return -UAPI_EIO;
    }
    return 0;
}

static int tpm_start_policy_session(uint32_t *session)
{
    uint8_t parameters[64];
    uint8_t response[TPM2_MAX_RESPONSE];
    size_t response_size;
    size_t position = 0;
    uint32_t rc;
    int status;

    write_be32(parameters + position, TPM2_RH_NULL);
    position += 4u;
    write_be32(parameters + position, TPM2_RH_NULL);
    position += 4u;
    write_be16(parameters + position, 32u);
    position += 2u;
    memset(parameters + position, 0, 32u);
    position += 32u;
    write_be16(parameters + position, 0u);
    position += 2u;
    parameters[position++] = TPM2_SE_POLICY;
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_SHA256);
    position += 2u;

    status = tpm_command_handles(TPM2_CC_START_AUTH_SESSION,
                                 TPM2_ST_NO_SESSIONS, NULL, 0u, NULL, 0u,
                                 parameters, position, response,
                                 sizeof(response), &response_size, &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS || response_size < 14u) {
        return -UAPI_EIO;
    }
    *session = read_be32(response + TPM2_HEADER_SIZE);
    if (*session == 0u) {
        return -UAPI_EIO;
    }
    return 0;
}

static int tpm_policy_session_pcr(uint32_t session,
                                  const uint8_t select[TPM2_POLICY_SELECT_SIZE],
                                  const uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE])
{
    uint8_t parameters[TPM_PCR_DIGEST_SIZE + 2u +
                       TPM2_POLICY_SELECTION_SIZE];
    uint8_t response[64];
    uint32_t handles[1] = {session};
    size_t response_size;
    size_t position = 0;
    uint32_t rc;
    int status;

    write_be16(parameters + position, TPM_PCR_DIGEST_SIZE);
    position += 2u;
    memcpy(parameters + position, pcr_digest, TPM_PCR_DIGEST_SIZE);
    position += TPM_PCR_DIGEST_SIZE;
    tpm_policy_selection_bytes(select, parameters + position);
    position += TPM2_POLICY_SELECTION_SIZE;

    status = tpm_command_handles(TPM2_CC_POLICY_PCR, TPM2_ST_NO_SESSIONS,
                                 handles, 1u, NULL, 0u, parameters, position,
                                 response, sizeof(response), &response_size,
                                 &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS) {
        return -UAPI_EIO;
    }
    return 0;
}

static int tpm_unseal_object(uint32_t object, uint32_t session,
                             uint8_t *data, size_t data_capacity,
                             size_t *data_size)
{
    uint8_t auth[9];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint32_t handles[1] = {object};
    const uint8_t *field;
    uint16_t field_size;
    size_t response_size;
    size_t parameter_offset;
    size_t parameter_size;
    size_t offset;
    uint32_t rc;
    int status;

    (void)tpm_policy_auth(auth, session);
    status = tpm_command_handles(TPM2_CC_UNSEAL, TPM2_ST_SESSIONS, handles, 1u,
                                 auth, sizeof(auth), NULL, 0u, response,
                                 sizeof(response), &response_size, &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS) {
        return -UAPI_EIO;
    }
    if (!tpm_response_parameters(response, response_size, 0u, true,
                                 &parameter_offset, &parameter_size)) {
        return -UAPI_EIO;
    }
    offset = parameter_offset;
    if (!tpm_read_tpm2b(response, parameter_offset + parameter_size, &offset,
                        &field, &field_size) ||
        field_size > data_capacity) {
        return -UAPI_EIO;
    }
    memcpy(data, field, field_size);
    *data_size = field_size;
    return 0;
}

static void tpm_flush_context(uint32_t handle)
{
    uint8_t parameters[4];
    uint8_t response[32];
    size_t response_size;
    uint32_t rc;

    write_be32(parameters, handle);
    (void)tpm_command(TPM2_CC_FLUSH_CONTEXT, parameters, sizeof(parameters),
                      response, sizeof(response), &response_size, &rc);
}

/*
 * M44 attestation key. CreatePrimary under the endorsement hierarchy with a
 * restricted ECDSA P-256 template is deterministic for a given seed and
 * template, so the same AK is recreated on each boot without NV storage. The
 * handle and public area are cached for the life of the boot.
 */
static uint32_t attest_ak_handle;
static uint8_t attest_ak_public[TPM_AK_PUBLIC_MAX];
static size_t attest_ak_public_size;
static bool attest_ak_valid;

static int tpm_create_attest_key(void)
{
    uint8_t parameters[64];
    uint8_t auth[9];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint32_t handles[1] = {TPM2_RH_ENDORSEMENT};
    const uint8_t *field;
    uint16_t field_size;
    size_t response_size;
    size_t parameter_offset;
    size_t parameter_size;
    size_t position = 0;
    size_t offset;
    uint32_t rc;
    int status;

    if (attest_ak_valid) {
        return 0;
    }

    /* TPM2B_SENSITIVE_CREATE: empty userAuth and empty data. */
    write_be16(parameters + position, 4u);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;

    /* TPM2B_PUBLIC: restricted ECC P-256 signing key. */
    write_be16(parameters + position, TPM2_AK_PUBLIC_SIZE);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_ECC);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_SHA256);
    position += 2u;
    write_be32(parameters + position, TPM2_AK_ATTRIBUTES);
    position += 4u;
    write_be16(parameters + position, 0u);
    position += 2u;
    /* symmetric = NULL */
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    /* scheme = ECDSA/SHA-256 */
    write_be16(parameters + position, TPM2_ALG_ECDSA);
    position += 2u;
    write_be16(parameters + position, TPM2_ALG_SHA256);
    position += 2u;
    write_be16(parameters + position, TPM2_ECC_NIST_P256);
    position += 2u;
    /* kdf = NULL */
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    /* unique = empty point */
    write_be16(parameters + position, 0u);
    position += 2u;
    write_be16(parameters + position, 0u);
    position += 2u;

    write_be16(parameters + position, 0u);
    position += 2u;
    write_be32(parameters + position, 0u);
    position += 4u;

    (void)tpm_password_auth(auth);
    status = tpm_command_handles(TPM2_CC_CREATE_PRIMARY, TPM2_ST_SESSIONS,
                                 handles, 1u, auth, sizeof(auth), parameters,
                                 position, response, sizeof(response),
                                 &response_size, &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS ||
        !tpm_response_parameters(response, response_size, 1u, true,
                                 &parameter_offset, &parameter_size)) {
        return -UAPI_EIO;
    }
    offset = parameter_offset;
    if (!tpm_read_tpm2b(response, parameter_offset + parameter_size, &offset,
                        &field, &field_size) ||
        field_size == 0u || field_size > sizeof(attest_ak_public)) {
        return -UAPI_EIO;
    }
    attest_ak_handle = read_be32(response + TPM2_HEADER_SIZE);
    if (attest_ak_handle == 0u) {
        return -UAPI_EIO;
    }
    memcpy(attest_ak_public, field, field_size);
    attest_ak_public_size = field_size;
    attest_ak_valid = true;
    statistics.ak_creates++;
    return 0;
}

static bool tpm_quote_mask_indices(uint32_t mask, uint32_t indices[TPM_QUOTE_PCR_MAX],
                                   size_t *count)
{
    size_t found = 0u;

    if (mask == 0u || (mask >> UAPI_ATTEST_PCR_MASK_BITS) != 0u) {
        return false;
    }
    for (uint32_t index = 0u; index < UAPI_ATTEST_PCR_MASK_BITS; index++) {
        if ((mask & (1u << index)) == 0u) {
            continue;
        }
        if (found >= TPM_QUOTE_PCR_MAX) {
            return false;
        }
        indices[found++] = index;
    }
    *count = found;
    return found != 0u;
}

static int tpm_quote_check_attest(const uint8_t *attest, size_t attest_size,
                                  const uint8_t *nonce, size_t nonce_size,
                                  const uint8_t select[TPM2_POLICY_SELECT_SIZE],
                                  const uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE])
{
    const uint8_t *field;
    uint16_t field_size;
    size_t position;

    if (attest == NULL || attest_size < 8u ||
        read_be32(attest) != TPM_GENERATED_VALUE ||
        read_be16(attest + 4) != TPM2_ST_ATTEST_QUOTE) {
        return -UAPI_EIO;
    }
    position = 6u;
    /* qualifiedSigner */
    if (!tpm_read_tpm2b(attest, attest_size, &position, &field, &field_size)) {
        return -UAPI_EIO;
    }
    /* extraData = caller nonce */
    if (!tpm_read_tpm2b(attest, attest_size, &position, &field, &field_size) ||
        field_size != nonce_size ||
        memcmp(field, nonce, nonce_size) != 0) {
        return -UAPI_EIO;
    }
    /* clockInfo (17 bytes) and firmwareVersion (8 bytes). */
    if (position + 17u + 8u > attest_size) {
        return -UAPI_EIO;
    }
    position += 17u + 8u;
    /* TPML_PCR_SELECTION: one SHA-256 bank with a three-byte bitmap. */
    if (position + 4u + 2u + 1u + TPM2_POLICY_SELECT_SIZE > attest_size ||
        read_be32(attest + position) != 1u) {
        return -UAPI_EIO;
    }
    position += 4u;
    if (read_be16(attest + position) != TPM2_ALG_SHA256) {
        return -UAPI_EIO;
    }
    position += 2u;
    if (attest[position] != TPM2_POLICY_SELECT_SIZE) {
        return -UAPI_EIO;
    }
    position += 1u;
    if (memcmp(attest + position, select, TPM2_POLICY_SELECT_SIZE) != 0) {
        return -UAPI_EIO;
    }
    position += TPM2_POLICY_SELECT_SIZE;
    /* pcrDigest */
    if (!tpm_read_tpm2b(attest, attest_size, &position, &field, &field_size) ||
        field_size != TPM_PCR_DIGEST_SIZE ||
        memcmp(field, pcr_digest, TPM_PCR_DIGEST_SIZE) != 0) {
        return -UAPI_EIO;
    }
    return 0;
}

int tpm_attest_quote(const uint8_t *nonce, size_t nonce_size,
                     uint32_t pcr_mask,
                     uint8_t pcr_values[][TPM_PCR_DIGEST_SIZE],
                     size_t *pcr_count, uint8_t *ak_public,
                     size_t ak_capacity, size_t *ak_size,
                     uint8_t ak_fingerprint[TPM_PCR_DIGEST_SIZE],
                     uint8_t *quote, size_t quote_capacity,
                     size_t *quote_size, uint8_t *signature,
                     size_t signature_capacity, size_t *signature_size)
{
    uint8_t parameters[2u + TPM_QUOTE_NONCE_MAX + 2u +
                       TPM2_QUOTE_SELECTION_SIZE];
    uint8_t auth[9];
    uint8_t response[TPM2_MAX_RESPONSE];
    uint8_t select[TPM2_POLICY_SELECT_SIZE];
    uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE];
    uint32_t indices[TPM_QUOTE_PCR_MAX];
    uint32_t handles[1];
    const uint8_t *field;
    uint16_t field_size;
    size_t count;
    size_t response_size;
    size_t parameter_offset;
    size_t parameter_size;
    size_t position;
    size_t offset;
    uint32_t rc;
    int status;

    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (nonce == NULL || nonce_size == 0u ||
        nonce_size > TPM_QUOTE_NONCE_MAX || pcr_values == NULL ||
        pcr_count == NULL || ak_public == NULL || ak_size == NULL ||
        ak_fingerprint == NULL || quote == NULL || quote_size == NULL ||
        signature == NULL || signature_size == NULL ||
        !tpm_quote_mask_indices(pcr_mask, indices, &count)) {
        return -UAPI_EINVAL;
    }
    status = tpm_create_attest_key();
    if (status != 0) {
        statistics.quote_failures++;
        return status;
    }
    if (attest_ak_public_size > ak_capacity) {
        statistics.quote_failures++;
        return -UAPI_ENOSPC;
    }

    memset(select, 0, sizeof(select));
    for (size_t i = 0u; i < count; i++) {
        select[indices[i] / 8u] |= (uint8_t)(1u << (indices[i] % 8u));
        status = tpm_pcr_read(indices[i], pcr_values[i]);
        if (status != 0) {
            statistics.quote_failures++;
            return status;
        }
    }
    sha256_hash(pcr_values, count * TPM_PCR_DIGEST_SIZE, pcr_digest);

    position = 0u;
    write_be16(parameters + position, (uint16_t)nonce_size);
    position += 2u;
    memcpy(parameters + position, nonce, nonce_size);
    position += nonce_size;
    /* inScheme = NULL selects the AK's default ECDSA/SHA-256 scheme. */
    write_be16(parameters + position, TPM2_ALG_NULL);
    position += 2u;
    tpm_policy_selection_bytes(select, parameters + position);
    position += TPM2_QUOTE_SELECTION_SIZE;

    handles[0] = attest_ak_handle;
    (void)tpm_password_auth(auth);
    status = tpm_command_handles(TPM2_CC_QUOTE, TPM2_ST_SESSIONS, handles, 1u,
                                 auth, sizeof(auth), parameters, position,
                                 response, sizeof(response), &response_size,
                                 &rc);
    if (status != 0 || rc != TPM2_RC_SUCCESS ||
        !tpm_response_parameters(response, response_size, 0u, true,
                                 &parameter_offset, &parameter_size)) {
        statistics.quote_failures++;
        return -UAPI_EIO;
    }
    offset = parameter_offset;
    if (!tpm_read_tpm2b(response, parameter_offset + parameter_size, &offset,
                        &field, &field_size) ||
        field_size == 0u || field_size > quote_capacity ||
        field_size > TPM_QUOTE_MAX) {
        statistics.quote_failures++;
        return -UAPI_ENOSPC;
    }
    {
        size_t attest_size = field_size;
        size_t signature_bytes = parameter_offset + parameter_size - offset;

        if (signature_bytes < 8u || signature_bytes > signature_capacity ||
            signature_bytes > TPM_SIGNATURE_MAX) {
            statistics.quote_failures++;
            return -UAPI_ENOSPC;
        }
        /* TPMT_SIGNATURE: ECDSA/SHA-256 with two 32-byte ECC parameters. */
        if (read_be16(response + offset) != TPM2_ALG_ECDSA ||
            read_be16(response + offset + 2u) != TPM2_ALG_SHA256 ||
            read_be16(response + offset + 4u) != TPM_PCR_DIGEST_SIZE ||
            read_be16(response + offset + 6u + TPM_PCR_DIGEST_SIZE) !=
                TPM_PCR_DIGEST_SIZE ||
            signature_bytes != 8u + 2u * TPM_PCR_DIGEST_SIZE) {
            statistics.quote_failures++;
            return -UAPI_EIO;
        }
        status = tpm_quote_check_attest(field, attest_size, nonce, nonce_size,
                                        select, pcr_digest);
        if (status != 0) {
            statistics.quote_failures++;
            return status;
        }
        memcpy(quote, field, attest_size);
        *quote_size = attest_size;
        memcpy(signature, response + offset, signature_bytes);
        *signature_size = signature_bytes;
    }

    memcpy(ak_public, attest_ak_public, attest_ak_public_size);
    *ak_size = attest_ak_public_size;
    sha256_hash(attest_ak_public, attest_ak_public_size, ak_fingerprint);
    *pcr_count = count;
    statistics.quotes++;
    return 0;
}

int tpm_event_log_read(size_t offset, uint8_t *buffer, size_t capacity,
                       size_t *total)
{
    size_t available;

    if (total == NULL) {
        return -UAPI_EINVAL;
    }
    available = statistics.event_log_present ? statistics.event_log_bytes : 0u;
    *total = available;
    if (offset > available) {
        return -UAPI_EINVAL;
    }
    if (capacity == 0u) {
        return 0;
    }
    if (buffer == NULL) {
        return -UAPI_EINVAL;
    }
    if (capacity > available - offset) {
        capacity = available - offset;
    }
    memcpy(buffer, event_log_copy + offset, capacity);
    return 0;
}

static size_t tpm_sealed_blob_write(uint8_t *blob, size_t capacity,
                                    const uint8_t *private_blob,
                                    size_t private_size,
                                    const uint8_t *public_blob,
                                    size_t public_size)
{
    uint32_t magic = TPM2_SEALED_BLOB_MAGIC;
    uint16_t version = TPM2_SEALED_BLOB_VERSION;
    uint16_t zero = 0u;
    uint16_t private_field = (uint16_t)private_size;
    uint16_t public_field = (uint16_t)public_size;
    size_t total = TPM2_SEALED_BLOB_HEADER_SIZE + private_size + public_size;

    if (total > capacity || private_size > 0xffffu ||
        public_size > 0xffffu) {
        return 0u;
    }
    memcpy(blob, &magic, sizeof(magic));
    memcpy(blob + 4, &version, sizeof(version));
    memcpy(blob + 6, &zero, sizeof(zero));
    memcpy(blob + 8, &private_field, sizeof(private_field));
    memcpy(blob + 10, &public_field, sizeof(public_field));
    memcpy(blob + TPM2_SEALED_BLOB_HEADER_SIZE, private_blob, private_size);
    memcpy(blob + TPM2_SEALED_BLOB_HEADER_SIZE + private_size, public_blob,
           public_size);
    return total;
}

static bool tpm_sealed_blob_read(const uint8_t *blob, size_t blob_size,
                                 const uint8_t **private_blob,
                                 uint16_t *private_size,
                                 const uint8_t **public_blob,
                                 uint16_t *public_size)
{
    uint32_t magic;
    uint16_t version;
    uint16_t zero;

    if (blob_size < TPM2_SEALED_BLOB_HEADER_SIZE) {
        return false;
    }
    memcpy(&magic, blob, sizeof(magic));
    memcpy(&version, blob + 4, sizeof(version));
    memcpy(&zero, blob + 6, sizeof(zero));
    memcpy(private_size, blob + 8, sizeof(*private_size));
    memcpy(public_size, blob + 10, sizeof(*public_size));
    if (magic != TPM2_SEALED_BLOB_MAGIC ||
        version != TPM2_SEALED_BLOB_VERSION || zero != 0u ||
        *private_size == 0u || *public_size == 0u ||
        TPM2_SEALED_BLOB_HEADER_SIZE + (size_t)*private_size +
                (size_t)*public_size !=
            blob_size) {
        return false;
    }
    *private_blob = blob + TPM2_SEALED_BLOB_HEADER_SIZE;
    *public_blob = *private_blob + *private_size;
    return true;
}

int tpm_seal_data(enum tpm_seal_policy policy, const uint8_t *data,
                  size_t data_size,
                  uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                  uint8_t *blob, size_t blob_capacity, size_t *blob_size)
{
    uint8_t select[TPM2_POLICY_SELECT_SIZE];
    uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE];
    uint8_t private_blob[256];
    uint8_t public_blob[128];
    size_t private_size = 0u;
    size_t public_size = 0u;
    uint32_t primary = 0u;
    int status;

    if (blob_size != NULL) {
        *blob_size = 0u;
    }
    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (data == NULL || data_size == 0u || policy_digest == NULL ||
        blob == NULL || blob_size == NULL) {
        return -UAPI_EINVAL;
    }

    status = tpm_policy_values(policy, select, pcr_digest, policy_digest);
    if (status != 0) {
        statistics.seal_failures++;
        return status;
    }
    status = tpm_create_primary(&primary);
    if (status == 0) {
        status = tpm_create_sealed(primary, policy_digest, data, data_size,
                                   private_blob, sizeof(private_blob),
                                   &private_size, public_blob,
                                   sizeof(public_blob), &public_size);
    }
    if (primary != 0u) {
        tpm_flush_context(primary);
    }
    if (status != 0) {
        statistics.seal_failures++;
        return status;
    }
    *blob_size = tpm_sealed_blob_write(blob, blob_capacity, private_blob,
                                       private_size, public_blob, public_size);
    if (*blob_size == 0u) {
        statistics.seal_failures++;
        return -UAPI_ENOMEM;
    }
    statistics.seals++;
    return 0;
}

int tpm_unseal_data(enum tpm_seal_policy policy,
                    const uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                    const uint8_t *blob, size_t blob_size, uint8_t *data,
                    size_t data_capacity, size_t *data_size)
{
    uint8_t select[TPM2_POLICY_SELECT_SIZE];
    uint8_t pcr_digest[TPM_PCR_DIGEST_SIZE];
    uint8_t current[TPM_PCR_DIGEST_SIZE];
    uint8_t secret[128];
    const uint8_t *private_blob;
    const uint8_t *public_blob;
    uint16_t private_size;
    uint16_t public_size;
    size_t recovered_size = 0u;
    uint32_t primary = 0u;
    uint32_t object = 0u;
    uint32_t session = 0u;
    int status;

    if (data_size != NULL) {
        *data_size = 0u;
    }
    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (policy_digest == NULL || blob == NULL || data == NULL ||
        data_size == NULL) {
        return -UAPI_EINVAL;
    }
    if (!tpm_sealed_blob_read(blob, blob_size, &private_blob, &private_size,
                              &public_blob, &public_size)) {
        statistics.unseal_failures++;
        return -UAPI_EINVAL;
    }
    status = tpm_policy_values(policy, select, pcr_digest, current);
    if (status != 0) {
        statistics.unseal_failures++;
        return status;
    }
    if (memcmp(current, policy_digest, TPM_PCR_DIGEST_SIZE) != 0) {
        statistics.unseal_failures++;
        return -UAPI_EACCES;
    }

    status = tpm_create_primary(&primary);
    if (status == 0) {
        status = tpm_load_sealed(primary, private_blob, private_size,
                                 public_blob, public_size, &object);
    }
    if (status == 0) {
        status = tpm_start_policy_session(&session);
    }
    if (status == 0) {
        status = tpm_policy_session_pcr(session, select, pcr_digest);
    }
    if (status == 0) {
        status = tpm_unseal_object(object, session, secret, sizeof(secret),
                                   &recovered_size);
    }
    if (session != 0u) {
        tpm_flush_context(session);
    }
    if (object != 0u) {
        tpm_flush_context(object);
    }
    if (primary != 0u) {
        tpm_flush_context(primary);
    }
    if (status != 0) {
        statistics.unseal_failures++;
        return status;
    }
    if (recovered_size > data_capacity) {
        statistics.unseal_failures++;
        return -UAPI_ENOMEM;
    }
    memcpy(data, secret, recovered_size);
    *data_size = recovered_size;
    statistics.unseals++;
    return 0;
}

int tpm_random_bytes(uint8_t *buffer, size_t size)
{
    uint8_t parameters[2];
    uint8_t response[128];
    size_t offset = 0u;
    int status;

    if (detected_state != TPM_STATE_READY || !statistics.started) {
        return -UAPI_ENODEV;
    }
    if (buffer == NULL || size == 0u) {
        return -UAPI_EINVAL;
    }
    while (offset < size) {
        size_t chunk = size - offset;
        size_t response_size;
        size_t parameter_offset;
        size_t parameter_size;
        size_t position;
        const uint8_t *field;
        uint16_t field_size;
        uint32_t rc;

        if (chunk > 64u) {
            chunk = 64u;
        }
        write_be16(parameters, (uint16_t)chunk);
        status = tpm_command(TPM2_CC_GET_RANDOM, parameters,
                             sizeof(parameters), response, sizeof(response),
                             &response_size, &rc);
        if (status != 0 || rc != TPM2_RC_SUCCESS ||
            !tpm_response_parameters(response, response_size, 0u, false,
                                     &parameter_offset, &parameter_size)) {
            return -UAPI_EIO;
        }
        position = parameter_offset;
        if (!tpm_read_tpm2b(response, parameter_offset + parameter_size,
                            &position, &field, &field_size) ||
            field_size > chunk) {
            return -UAPI_EIO;
        }
        if (field_size == 0u) {
            return -UAPI_EIO;
        }
        memcpy(buffer + offset, field, field_size);
        offset += field_size;
    }
    statistics.random_bytes += size;
    return 0;
}

static int tcg_digest_size(uint16_t algorithm_id)
{
    for (uint32_t i = 0; i < digest_size_count; i++) {
        if (digest_sizes[i].algorithm_id == algorithm_id) {
            return digest_sizes[i].digest_size;
        }
    }
    return -1;
}

static bool tpm_parse_event_log_header(void)
{
    struct tcg_pcr_event header;
    const uint8_t *spec;
    size_t position;
    uint32_t algorithm_count;
    uint8_t vendor_size;

    if (event_log.bytes < sizeof(header)) {
        return false;
    }
    memcpy(&header, event_log_copy, sizeof(header));
    if (header.event_type != TCG_EV_NO_ACTION ||
        header.event_size < TCG_LOG_SPEC_SIGNATURE_SIZE) {
        return false;
    }
    if (sizeof(header) + (size_t)header.event_size > event_log.bytes) {
        return false;
    }
    spec = event_log_copy + sizeof(header);
    if (memcmp(spec, TCG_LOG_SPEC_SIGNATURE,
               TCG_LOG_SPEC_SIGNATURE_SIZE) != 0) {
        return false;
    }
    if (header.event_size < 28u) {
        return false;
    }

    algorithm_count = read_le32(spec + 24);
    if (algorithm_count == 0u || algorithm_count > TCG_MAX_ALGORITHMS) {
        return false;
    }
    position = 28u;
    digest_size_count = 0;
    for (uint32_t i = 0; i < algorithm_count; i++) {
        struct tcg_algorithm_size size;

        if (position + sizeof(size) > header.event_size) {
            return false;
        }
        memcpy(&size, spec + position, sizeof(size));
        if (size.digest_size == 0u ||
            size.digest_size > 64u ||
            tcg_digest_size(size.algorithm_id) >= 0) {
            return false;
        }
        digest_sizes[digest_size_count++] = size;
        position += sizeof(size);
    }
    if (position + 1u > header.event_size) {
        return false;
    }
    vendor_size = spec[position++];
    if (position + vendor_size > header.event_size) {
        return false;
    }
    if (tcg_digest_size(TPM2_ALG_SHA256) < 0) {
        return false;
    }

    event_log_records_offset = sizeof(header) + header.event_size;
    return true;
}

static bool tpm_event_log_next(size_t *position, struct tcg_event_record *record)
{
    struct tcg_pcr_event2_head head;
    uint32_t event_size;
    uint32_t seen = 0;

    if (*position + sizeof(head) > event_log.bytes) {
        return false;
    }
    memcpy(&head, event_log_copy + *position, sizeof(head));
    *position += sizeof(head);
    if (head.digest_count == 0u || head.digest_count > digest_size_count) {
        return false;
    }

    record->pcr_index = head.pcr_index;
    record->event_type = head.event_type;
    record->sha256 = NULL;

    for (uint32_t i = 0; i < head.digest_count; i++) {
        uint16_t algorithm_id;
        int size;

        if (*position + 2u > event_log.bytes) {
            return false;
        }
        algorithm_id = read_le16(event_log_copy + *position);
        *position += 2u;
        size = tcg_digest_size(algorithm_id);
        if (size < 0) {
            return false;
        }
        if (*position + (size_t)size > event_log.bytes) {
            return false;
        }
        if (algorithm_id == TPM2_ALG_SHA256) {
            if (seen != 0u) {
                return false;
            }
            seen = 1u;
            record->sha256 = event_log_copy + *position;
        }
        *position += (size_t)size;
    }
    if (*position + 4u > event_log.bytes) {
        return false;
    }
    event_size = read_le32(event_log_copy + *position);
    *position += 4u;
    if (*position + event_size > event_log.bytes) {
        return false;
    }
    record->data = event_log_copy + *position;
    record->data_size = event_size;
    *position += event_size;
    return true;
}

static bool starts_with(const uint8_t *data, uint32_t data_size,
                        const char *prefix)
{
    size_t length = strlen(prefix);

    return data_size >= length && memcmp(data, prefix, length) == 0;
}

static bool tpm_parse_event_log(void)
{
    uint8_t pcr8[TPM_PCR_DIGEST_SIZE];
    uint8_t pcr9[TPM_PCR_DIGEST_SIZE];
    uint8_t tpm_pcr8[TPM_PCR_DIGEST_SIZE];
    uint8_t tpm_pcr9[TPM_PCR_DIGEST_SIZE];
    size_t position;
    struct tcg_event_record record;
    bool pcr8_replayable = true;
    bool pcr9_replayable = true;

    memset(&event_log, 0, sizeof(event_log));
    event_log.present = true;
    event_log.format = (uint32_t)boot_tpm_event_log_format();
    event_log.bytes = (uint32_t)statistics.event_log_bytes;
    if (event_log.format != TCG_EVENT_LOG_FORMAT_TCG2) {
        pr_error("tpm: unsupported event log format %u", event_log.format);
        statistics.event_log_parsed = false;
        return false;
    }
    if (!tpm_parse_event_log_header()) {
        statistics.event_log_parsed = false;
        return false;
    }

    memset(pcr8, 0, sizeof(pcr8));
    memset(pcr9, 0, sizeof(pcr9));
    position = event_log_records_offset;
    while (position < event_log.bytes) {
        if (!tpm_event_log_next(&position, &record)) {
            statistics.event_log_parsed = false;
            return false;
        }
        event_log.records++;
        statistics.event_records++;
        if (record.pcr_index == TPM2_PCR_BOOT_AUTH) {
            event_log.pcr8_events++;
            if (record.sha256 == NULL) {
                pcr8_replayable = false;
            } else {
                tpm_sha256_extend(pcr8, record.sha256);
            }
        } else if (record.pcr_index == TPM2_PCR_LOADED_IMAGES) {
            event_log.pcr9_events++;
            if (record.sha256 == NULL) {
                pcr9_replayable = false;
            } else {
                tpm_sha256_extend(pcr9, record.sha256);
            }
        }
        if (starts_with(record.data, record.data_size, "cmdline: ")) {
            event_log.cmdline_events++;
        } else if (starts_with(record.data, record.data_size,
                               "module_path: ")) {
            event_log.module_path_events++;
        } else if (starts_with(record.data, record.data_size, "path: ")) {
            event_log.path_events++;
        }
        statistics.replay_events++;
    }

    memcpy(event_log.pcr8, pcr8, sizeof(pcr8));
    memcpy(event_log.pcr9, pcr9, sizeof(pcr9));
    event_log.parsed = true;
    statistics.event_log_parsed = true;

    if (pcr8_replayable && tpm_pcr_read(TPM2_PCR_BOOT_AUTH, tpm_pcr8) == 0) {
        event_log.pcr8_match = memcmp(pcr8, tpm_pcr8, sizeof(pcr8)) == 0;
        if (event_log.pcr8_match) {
            statistics.replay_matches++;
        } else {
            statistics.replay_failures++;
        }
    } else {
        statistics.replay_failures++;
    }
    if (pcr9_replayable && tpm_pcr_read(TPM2_PCR_LOADED_IMAGES, tpm_pcr9) == 0) {
        event_log.pcr9_match = memcmp(pcr9, tpm_pcr9, sizeof(pcr9)) == 0;
        if (event_log.pcr9_match) {
            statistics.replay_matches++;
        } else {
            statistics.replay_failures++;
        }
    } else {
        statistics.replay_failures++;
    }

    event_log.replay_ok = event_log.pcr8_match && event_log.pcr9_match;
    statistics.replay_ok = event_log.replay_ok;
    return true;
}

static bool tpm_capture_event_log(void)
{
    uint64_t size;
    uint64_t address;

    if (event_log_copied) {
        return event_log.parsed;
    }
    event_log_copied = true;

    if (!boot_tpm_event_log_available()) {
        event_log.present = false;
        statistics.event_log_present = false;
        return false;
    }
    size = boot_tpm_event_log_size();
    address = boot_tpm_event_log_address();
    if (size == 0u || address == 0u) {
        return false;
    }
    if (size > TPM_EVENT_LOG_CAPACITY) {
        pr_warn("tpm: event log truncated from %llu to %u bytes",
                (unsigned long long)size, (unsigned int)TPM_EVENT_LOG_CAPACITY);
        size = TPM_EVENT_LOG_CAPACITY;
    }
    memcpy(event_log_copy, (const void *)(uintptr_t)address, (size_t)size);
    statistics.event_log_bytes = size;
    statistics.event_log_present = true;
    return tpm_parse_event_log();
}

bool tpm_replay_pcr(uint32_t index, uint8_t out[TPM_PCR_DIGEST_SIZE])
{
    size_t position;
    struct tcg_event_record record;
    bool extended = false;

    if (!event_log.parsed || out == NULL) {
        return false;
    }
    memset(out, 0, TPM_PCR_DIGEST_SIZE);
    position = event_log_records_offset;
    while (position < event_log.bytes) {
        if (!tpm_event_log_next(&position, &record)) {
            return false;
        }
        if (record.pcr_index == index) {
            if (record.sha256 == NULL) {
                return false;
            }
            tpm_sha256_extend(out, record.sha256);
            extended = true;
        }
    }
    return extended;
}

static void measurement_append(const char *label, const void *data,
                               size_t data_size)
{
    struct tpm_measurement *entry;
    size_t copy_size;

    if (measurement_log.count >= TPM_MEASUREMENT_MAX || label == NULL) {
        return;
    }
    entry = &measurement_log.entries[measurement_log.count++];
    memset(entry, 0, sizeof(*entry));
    (void)strlcpy(entry->label, label, sizeof(entry->label));
    copy_size = data_size;
    if (copy_size > TPM_MEASUREMENT_DATA_MAX) {
        copy_size = TPM_MEASUREMENT_DATA_MAX;
    }
    if (data != NULL && copy_size != 0u) {
        memcpy(entry->data, data, copy_size);
    }
    entry->data_length = (uint16_t)copy_size;
}

static const char *module_basename(const char *path)
{
    const char *base = path;

    for (const char *cursor = path; *cursor != '\0'; cursor++) {
        if (*cursor == '/') {
            base = cursor + 1;
        }
    }
    return base;
}

static void tpm_measure_kernel(void)
{
    uint8_t chain[TPM_PCR_DIGEST_SIZE];
    uint8_t initial[TPM_PCR_DIGEST_SIZE];
    uint8_t readback[TPM_PCR_DIGEST_SIZE];
    char build[96];
    char label[TPM_MEASUREMENT_LABEL_MAX];
    bool tpm_backed = detected_state == TPM_STATE_READY &&
                      statistics.started;

    memset(&measurement_log, 0, sizeof(measurement_log));
    measurement_log.tpm_backed = tpm_backed;
    if (tpm_backed && tpm_pcr_read(TPM2_PCR_KERNEL, initial) == 0) {
        memcpy(measurement_log.initial, initial, sizeof(initial));
    } else {
        memset(measurement_log.initial, 0, sizeof(initial));
    }

    (void)ksnprintf(build, sizeof(build), "%s (%s)", kernel_build_id(),
                    kernel_build_date());
    measurement_append("kernel-build", build, strlen(build));
    measurement_append("cmdline", boot_cmdline(), strlen(boot_cmdline()));
    measurement_append("secureboot",
                       secureboot_state_name(secureboot_get_state()),
                       strlen(secureboot_state_name(secureboot_get_state())));

    for (uint32_t i = 0; i < module_count(); i++) {
        const struct kernel_module *module = module_get(i);
        struct kmod_signature_trailer trailer;

        if (module == NULL ||
            !kmod_signature_present(module->data, module->size)) {
            continue;
        }
        memcpy(&trailer,
               module->data + module->size - KMOD_SIGNATURE_TRAILER_SIZE,
               sizeof(trailer));
        (void)ksnprintf(label, sizeof(label), "module:%s",
                        module_basename(module->path));
        measurement_append(label, trailer.digest, sizeof(trailer.digest));
        measurement_log.module_measurements++;
    }

    memcpy(chain, measurement_log.initial, sizeof(chain));
    for (uint32_t i = 0; i < measurement_log.count; i++) {
        struct tpm_measurement *entry = &measurement_log.entries[i];

        sha256_hash(entry->data, entry->data_length, entry->digest);
        tpm_sha256_extend(chain, entry->digest);
        memcpy(entry->chain, chain, sizeof(chain));
    }
    memcpy(measurement_log.final, chain, sizeof(chain));
    measurement_log.replayed = true;

    /*
     * The software log and its chain are complete before any hardware command
     * runs, so a TPM fault cannot leave a half-populated measurement record.
     */
    if (tpm_backed) {
        for (uint32_t i = 0; i < measurement_log.count; i++) {
            if (tpm_pcr_extend(TPM2_PCR_KERNEL,
                               measurement_log.entries[i].digest) != 0) {
                pr_error("tpm: PCR 10 extend failed at entry %u",
                         (unsigned int)i);
                tpm_backed = false;
                break;
            }
        }
    }
    measurement_log.tpm_backed = tpm_backed;
    statistics.measured = true;

    if (tpm_backed &&
        tpm_pcr_read(TPM2_PCR_KERNEL, readback) == 0 &&
        memcmp(readback, chain, sizeof(chain)) == 0) {
        measurement_log.pcr_match = true;
        statistics.pcr10_match = true;
    }
}

int tpm_parse_boot(const char *cmdline, enum tpm_policy *policy, bool *present)
{
    size_t position = 0;
    bool found = false;

    if (cmdline == NULL || policy == NULL || present == NULL) {
        return -UAPI_EINVAL;
    }
    *policy = TPM_POLICY_AUTO;
    *present = false;

    while (cmdline[position] != '\0') {
        size_t start;
        size_t end;
        size_t length;
        enum tpm_policy requested;

        while (cmdline[position] == ' ' || cmdline[position] == '\t' ||
               cmdline[position] == '\n' || cmdline[position] == '\r') {
            position++;
        }
        start = position;
        while (cmdline[position] != '\0' &&
               cmdline[position] != ' ' && cmdline[position] != '\t' &&
               cmdline[position] != '\n' && cmdline[position] != '\r') {
            position++;
        }
        end = position;
        length = end - start;
        if (length >= 3u &&
            strncmp(&cmdline[start], "tpm", 3) == 0 &&
            (length < TPM_TOKEN_PREFIX_LENGTH ||
             strncmp(&cmdline[start], TPM_TOKEN_PREFIX,
                     TPM_TOKEN_PREFIX_LENGTH) != 0)) {
            return -UAPI_EINVAL;
        }
        if (length < TPM_TOKEN_PREFIX_LENGTH ||
            strncmp(&cmdline[start], TPM_TOKEN_PREFIX,
                    TPM_TOKEN_PREFIX_LENGTH) != 0) {
            continue;
        }
        if (length == TPM_TOKEN_PREFIX_LENGTH + 3u &&
            strncmp(&cmdline[start + TPM_TOKEN_PREFIX_LENGTH], "off", 3) == 0) {
            requested = TPM_POLICY_OFF;
        } else if (length == TPM_TOKEN_PREFIX_LENGTH + 4u &&
                   strncmp(&cmdline[start + TPM_TOKEN_PREFIX_LENGTH],
                           "auto", 4) == 0) {
            requested = TPM_POLICY_AUTO;
        } else if (length == TPM_TOKEN_PREFIX_LENGTH + 7u &&
                   strncmp(&cmdline[start + TPM_TOKEN_PREFIX_LENGTH],
                           "require", 7) == 0) {
            requested = TPM_POLICY_REQUIRE;
        } else {
            return -UAPI_EINVAL;
        }
        *present = true;
        if (!found || requested > *policy) {
            *policy = requested;
        }
        found = true;
    }
    return 0;
}

enum tpm_decision tpm_evaluate(enum tpm_policy policy, enum tpm_state state)
{
    statistics.policy_checks++;
    if (policy == TPM_POLICY_OFF) {
        return TPM_DISABLED;
    }
    if (state == TPM_STATE_READY) {
        return TPM_BOOT_MEASURED;
    }
    if (policy == TPM_POLICY_REQUIRE) {
        statistics.denials++;
        return TPM_BOOT_DENIED;
    }
    return TPM_BOOT_FALLBACK;
}

void tpm_audit_state(void)
{
    uint64_t flags = (uint64_t)detected_state |
                     ((uint64_t)statistics.acpi_present << 8) |
                     ((uint64_t)statistics.crb_present << 9) |
                     ((uint64_t)statistics.started << 10) |
                     ((uint64_t)statistics.self_tested << 11) |
                     ((uint64_t)statistics.fallback << 12) |
                     ((uint64_t)statistics.event_log_present << 13) |
                     ((uint64_t)statistics.replay_ok << 14) |
                     ((uint64_t)statistics.measured << 15) |
                     ((uint64_t)boot_policy << 16);

    (void)audit_emit(AUDIT_TYPE_TPM_STATE,
                     detected_state == TPM_STATE_READY ? 0 : -UAPI_ENODEV,
                     flags, (uint64_t)boot_policy);
}

int tpm_apply_boot(const char *cmdline)
{
    enum tpm_policy requested;
    enum tpm_decision decision;
    bool present;
    int status;

    status = tpm_parse_boot(cmdline, &requested, &present);
    if (status != 0) {
        pr_error("tpm: invalid boot policy token");
        return status;
    }
    boot_policy = requested;
    policy_present = present;
    statistics.policy = (uint32_t)boot_policy;
    tpm_probe();

    if (boot_policy == TPM_POLICY_OFF) {
        detected_state = TPM_STATE_DISABLED;
        statistics.state = (uint32_t)detected_state;
        statistics.fallback = false;
        tpm_audit_state();
        return 0;
    }

    if (detected_state == TPM_STATE_READY) {
        if (tpm_startup() != 0) {
            detected_state = TPM_STATE_ERROR;
        } else if (!tpm_capture_event_log()) {
            pr_warn("tpm: event log unavailable or unparsable");
        }
    }
    statistics.state = (uint32_t)detected_state;

    decision = tpm_evaluate(boot_policy, detected_state);
    statistics.fallback = decision == TPM_BOOT_FALLBACK;
    if (decision == TPM_BOOT_DENIED) {
        uint64_t flags = (uint64_t)detected_state |
                         ((uint64_t)statistics.acpi_present << 8) |
                         ((uint64_t)statistics.crb_present << 9) |
                         ((uint64_t)boot_policy << 16);

        pr_error("tpm: denied policy=%s state=%s acpi=%u crb=%u started=%u",
                 tpm_policy_name(boot_policy),
                 tpm_state_name(detected_state),
                 statistics.acpi_present ? 1u : 0u,
                 statistics.crb_present ? 1u : 0u,
                 statistics.started ? 1u : 0u);
        (void)audit_emit(AUDIT_TYPE_TPM_DENIED, -UAPI_EPERM, flags,
                         (uint64_t)boot_policy);
        return -UAPI_EPERM;
    }

    tpm_measure_kernel();
    if (statistics.fallback) {
        statistics.pcr10_match = false;
    }
    tpm_audit_state();
    return 0;
}

void tpm_report(void)
{
    const struct tpm_event_log_info *log = &event_log;
    const struct tpm_measurement_log *measurements = &measurement_log;
    const char *replay = "absent";
    const char *pcr10 = "none";

    if (log->parsed) {
        replay = log->replay_ok ? "ok" : "mismatch";
    }
    if (measurements->tpm_backed) {
        pcr10 = measurements->pcr_match ? "ok" : "mismatch";
    } else if (measurements->replayed) {
        pcr10 = "software";
    }

    pr_info("tpm: state=%s policy=%s acpi=%u crb=%u started=%u selftest=%u pcr_reads=%llu extends=%llu event_log=%llu records=%llu replay=%s pcr8=%u pcr9=%u measurements=%u modules=%u pcr10=%s errors=%llu denials=%llu",
            tpm_state_name(detected_state),
            tpm_policy_name(boot_policy),
            statistics.acpi_present ? 1u : 0u,
            statistics.crb_present ? 1u : 0u,
            statistics.started ? 1u : 0u,
            statistics.self_tested ? 1u : 0u,
            (unsigned long long)statistics.pcr_reads,
            (unsigned long long)statistics.pcr_extends,
            (unsigned long long)statistics.event_log_bytes,
            (unsigned long long)statistics.event_records,
            replay,
            log->pcr8_match ? 1u : 0u,
            log->pcr9_match ? 1u : 0u,
            measurements->count,
            measurements->module_measurements,
            pcr10,
            (unsigned long long)statistics.command_failures,
            (unsigned long long)statistics.denials);
}

enum tpm_state tpm_get_state(void)
{
    return detected_state;
}

enum tpm_policy tpm_get_policy(void)
{
    return boot_policy;
}

bool tpm_policy_present(void)
{
    return policy_present;
}

bool tpm_available(void)
{
    return statistics.crb_present;
}

uint64_t tpm_acpi_control_address(void)
{
    return acpi_control_address;
}

uint32_t tpm_acpi_start_method(void)
{
    return acpi_start_method;
}

const struct tpm_stats *tpm_get_stats(void)
{
    return &statistics;
}

const struct tpm_event_log_info *tpm_get_event_log_info(void)
{
    return &event_log;
}

const struct tpm_measurement_log *tpm_get_measurement_log(void)
{
    return &measurement_log;
}

const char *tpm_state_name(enum tpm_state state)
{
    switch (state) {
    case TPM_STATE_UNSUPPORTED:
        return "unsupported";
    case TPM_STATE_READY:
        return "ready";
    case TPM_STATE_ERROR:
        return "error";
    case TPM_STATE_DISABLED:
        return "disabled";
    default:
        return "unknown";
    }
}

const char *tpm_policy_name(enum tpm_policy policy)
{
    switch (policy) {
    case TPM_POLICY_OFF:
        return "off";
    case TPM_POLICY_AUTO:
        return "auto";
    case TPM_POLICY_REQUIRE:
        return "require";
    default:
        return "unknown";
    }
}

const char *tpm_decision_name(enum tpm_decision decision)
{
    switch (decision) {
    case TPM_DISABLED:
        return "disabled";
    case TPM_BOOT_MEASURED:
        return "measured";
    case TPM_BOOT_FALLBACK:
        return "fallback";
    case TPM_BOOT_DENIED:
        return "denied";
    default:
        return "unknown";
    }
}
