/*****************************************************************************
*
* COPYRIGHT 1993 - COLORADO MEMORY SYSTEMS, INC.
* ALL RIGHTS RESERVED.
*
******************************************************************************
*
* FILE: \SE\DRIVER\Q117KDI\NT\SRC\0X15A08.C
*
* FUNCTION: kdi_GetConfigurationInformation
*
* PURPOSE:
*
* HISTORY:
*		$Log:   J:\se.vcs\driver\q117kdi\nt\src\0x15a08.c  $
*
*	   Rev 1.1   18 Jan 1994 16:28:56   KEVINKES
*	Fixed compile errors and added debug changes.
*
*	   Rev 1.0   02 Dec 1993 15:06:32   KEVINKES
*	Initial Revision.
*
*****************************************************************************/
#define FCT_ID 0x15A08
#include "include\public\adi_api.h"
#include "include\public\frb_api.h"
#include "q117kdi\include\kdiwhio.h"
#include "q117kdi\include\kdiwpriv.h"
#include "include\private\kdi_pub.h"
/*endinclude*/

NTSTATUS kdi_GetConfigurationInformation
(
/* INPUT PARAMETERS:  */


/* UPDATE PARAMETERS: */

/* OUTPUT PARAMETERS: */

   ConfigDataPtr *config_data_ptr_ptr

)
/* COMMENTS: *****************************************************************
 *
 * Routine Description:
 *
 *    This routine is called by DriverEntry() to get information about the
 *    devices to be supported from configuration mangement and/or the
 *    hardware architecture layer (HAL).
 *
 * Arguments:
 *
 *    config_data_ptr_ptr - a pointer to the pointer to a data structure that
 *    describes the controllers and the drives attached to them
 *
 * Return Value:
 *
 *    Returns STATUS_SUCCESS unless there is no drive 0 or we didn't get
 *    any configuration information.
 *    NOTE: FUTURE return values may change when config mgr is finished.
 *
 * DEFINITIONS: *************************************************************/
{

/* DATA: ********************************************************************/

   INTERFACE_TYPE interface_type;
   NTSTATUS nt_status;
   dUDWord i;

/* CODE: ********************************************************************/

   *config_data_ptr_ptr = ExAllocatePool(
                        PagedPool,
                        sizeof(ConfigData)
                        );

   if (*config_data_ptr_ptr == dNULL_PTR) {

      return STATUS_INSUFFICIENT_RESOURCES;

   }

   /*
    * Zero out the config structure and fill in the actual
    * controller numbers with -1's so that the callback routine
    * can recognize a new controller.
    */

   RtlZeroMemory(
      *config_data_ptr_ptr,
      sizeof(ConfigData)
      );

   for (
      i = 0;
      i < MAXIMUM_CONTROLLERS_PER_MACHINE;
      i++
      ) {

      (*config_data_ptr_ptr)->controller[i].actual_controller_number = -1;

   }

   /*
    * Manually add Colorado FC-20 ISA controller
    */
   {
      ConfigDataPtr config = *config_data_ptr_ptr;
      dUDWord slot;

      /* Reset slots so FC-20 is controller[0] and motherboard FDC isn't probed */
      config->number_of_controllers = 0;
      slot = 0;

      if (slot < MAXIMUM_CONTROLLERS_PER_MACHINE) {
         ConfigControllerDataPtr controller = &config->controller[slot];
         DEVICE_DESCRIPTION device_desc;
         PHYSICAL_ADDRESS port_addr;
         dBoolean mapped_address;

         /* Conflict-free FC-20 settings (avoids motherboard FDC on IRQ 6 / DMA 2) */
         ULONG fc20_port = 0x180;
         ULONG fc20_irq  = 7;       /* Must be 3-7 or 9 (avoid IRQ 6 if FDC is active) */
         ULONG fc20_dma  = 3;       /* Must be 1, 2, or 3 (avoid DMA 2 if FDC is active) */

         controller->actual_controller_number = slot;
         controller->interface_type           = Isa;
         controller->bus_number               = 0;
         controller->sharable_vector          = dTRUE;
         controller->save_float_state         = dFALSE;

         /* 1. Map 8-byte I/O port range at 0x180 */
         port_addr.LowPart  = fc20_port;
         port_addr.HighPart = 0;
         controller->span_of_controller_address = 8;
         controller->original_base_address      = port_addr;
         controller->controller_base_address    =
            kdi_GetControllerBase(
               Isa,
               0,
               port_addr,
               controller->span_of_controller_address,
               dTRUE,
               &mapped_address
            );

         /* 2. Wake up & program jumperless FC-20 ASIC (always) */
         if (controller->controller_base_address != NULL) {
            PUCHAR base = (PUCHAR)controller->controller_base_address;
            /*
             * Always run the full wake/program sequence, whether the card
             * is asleep (cold boot) or already awake (service restart,
             * warm reboot), so IRQ/DMA/base are always latched to the
             * values above.
             */
            {
               static const UCHAR inbs_magic[] = {
                  0x3, 0x3, 0x0, 0x4, 0x7, 0x2, 0x5, 0x3, 0x1, 0x4,
                  0x3, 0x5, 0x2, 0x0, 0x3, 0x7, 0x4, 0x2,
                  0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7
               };
               UCHAR cardConfig = 0;
               int idx;

               /* Clear state machine with 5us ISA bus pacing */
               for (idx = 0; idx < 26; idx++) {
                  READ_PORT_UCHAR(base + inbs_magic[idx]);
                  KeStallExecutionProcessor(5);
               }
               WRITE_PORT_UCHAR(base, 0x00);
               KeStallExecutionProcessor(5);
               READ_PORT_UCHAR(base); /* 0x93 = FC-20, 0x13 = FC-10 */

               WRITE_PORT_UCHAR(base, 0x08);
               KeStallExecutionProcessor(5);
               WRITE_PORT_UCHAR(base, 0x10);
               KeStallExecutionProcessor(5);

               /* Reset state machine & latch Base (1 = 0x180), IRQ, and DMA */
               WRITE_PORT_UCHAR(base + 7, 0x00); /* ccr */
               KeStallExecutionProcessor(5);
               for (idx = 0; idx < 26; idx++) {
                  READ_PORT_UCHAR(base + inbs_magic[idx]);
                  KeStallExecutionProcessor(5);
               }

               cardConfig = 1; /* Index 1 = 0x180 */
               cardConfig |= (UCHAR)(((fc20_irq == 9) ? 2 : fc20_irq) << 3);
               cardConfig |= (UCHAR)(fc20_dma << 6);
               WRITE_PORT_UCHAR(base, cardConfig);
               KeStallExecutionProcessor(10);

               /* Enable FC-20 FDC & DMA mode, 1 Mbps data rate (CCR bits 1:0 = 11) */
               WRITE_PORT_UCHAR(base + 7, 0x03); /* ccr: 1 Mbps */
               WRITE_PORT_UCHAR(base + 6, 0x00); /* dor2 */
               WRITE_PORT_UCHAR(base + 2, 0x08); /* dor: FDC_DMA_MODE */
               WRITE_PORT_UCHAR(base + 2, 0x08);
               WRITE_PORT_UCHAR(base + 6, 0x01); /* dor2 */
               KeStallExecutionProcessor(10);
               WRITE_PORT_UCHAR(base + 2, 0x0C); /* dor: DMA + RESET_NOT */
            }
         }

         /* 3. Translate ISA IRQ to NT system vector & IRQL */
         {
            KIRQL irql;
            KAFFINITY affinity;

            controller->controller_vector = HalGetInterruptVector(
               Isa,
               0,
               fc20_irq,
               fc20_irq,
               &irql,
               &affinity
            );
            controller->controller_irql = irql;
            controller->interrupt_mode  = Latched;
            controller->processor_mask  = affinity;
         }

         /* 4. Acquire ISA DMA adapter object */
         controller->original_dma_channel = fc20_dma;
         RtlZeroMemory(&device_desc, sizeof(DEVICE_DESCRIPTION));
         device_desc.Version       = DEVICE_DESCRIPTION_VERSION;
         device_desc.Master        = dFALSE;
         device_desc.DmaWidth      = Width8Bits;
         device_desc.DemandMode    = dTRUE;
         device_desc.MaximumLength = 32l * 1024l;
         device_desc.AutoInitialize= dFALSE;
         device_desc.ScatterGather = dFALSE;
         device_desc.DmaChannel    = fc20_dma;
         device_desc.InterfaceType = Isa;
         device_desc.DmaSpeed      = TypeA;

         controller->number_of_map_registers = BYTES_TO_PAGES(32l * 1024l);
         controller->adapter_object =
            HalGetAdapter(
               &device_desc,
               &controller->number_of_map_registers
            );

         if (controller->controller_base_address && controller->adapter_object) {
            controller->number_of_tape_drives++;
            controller->ok_to_use_this_controller = dTRUE;
            config->number_of_controllers = 1;
         }
      }
   }

   return STATUS_SUCCESS;
}
