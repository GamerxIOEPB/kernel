#include <stdint.h>

#include <kernel/io.h>
#include <kernel/pic.h>

static void pic_remap(void)
{
    /* Start initialization, cascade, edge triggered, ICW4 needed. */
    outb(PIC1_COMMAND, 0x11);
    io_wait();
    outb(PIC2_COMMAND, 0x11);
    io_wait();

    outb(PIC1_DATA, PIC_IRQ_BASE_MASTER);
    io_wait();
    outb(PIC2_DATA, PIC_IRQ_BASE_SLAVE);
    io_wait();

    outb(PIC1_DATA, 0x04); /* Slave is attached to master IRQ2. */
    io_wait();
    outb(PIC2_DATA, 0x02); /* Slave cascade identity. */
    io_wait();

    outb(PIC1_DATA, 0x01); /* 8086/88 mode. */
    io_wait();
    outb(PIC2_DATA, 0x01);
    io_wait();
}

void pic_mask_all(void)
{
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

void pic_init(void)
{
    pic_remap();
    pic_mask_all();
}

uint16_t pic_read_masks(void)
{
    return (uint16_t)inb(PIC1_DATA) | ((uint16_t)inb(PIC2_DATA) << 8);
}
