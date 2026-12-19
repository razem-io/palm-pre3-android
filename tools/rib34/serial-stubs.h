/* f_acm.c expects Qualcomm's android.c around it. The plain serial gadget
 * only carries a TTY, so the other transports are never reached. */
#include "u_serial.h"
#include <mach/usb_gadget_xport.h>
#define GSERIAL_NO_PORTS 3
int gsdio_setup(struct usb_gadget *g, unsigned n_ports)
{
	return -ENODEV;
}
int gsdio_connect(struct gserial * a0, u8 port_num)
{
	return -ENODEV;
}
void gsdio_disconnect(struct gserial * a0, u8 portno)
{
}
int gsmd_setup(struct usb_gadget *g, unsigned n_ports)
{
	return -ENODEV;
}
int gsmd_connect(struct gserial * a0, u8 port_num)
{
	return -ENODEV;
}
void gsmd_disconnect(struct gserial * a0, u8 portno)
{
}
int ghsic_ctrl_setup(unsigned int n, enum gadget_type t)
{
	return -ENODEV;
}
int ghsic_ctrl_connect(void *p, int port_num)
{
	return -ENODEV;
}
void ghsic_ctrl_disconnect(void *p, int port_num)
{
}
int ghsic_data_setup(unsigned int n, enum gadget_type t)
{
	return -ENODEV;
}
int ghsic_data_connect(void *p, int port_num)
{
	return -ENODEV;
}
void ghsic_data_disconnect(void *p, int port_num)
{
}
