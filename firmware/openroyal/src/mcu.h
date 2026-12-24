/*
 * OpenRoyal - microcontrôleur de la carte : MSP430F2618 (défaut, carte modifiée) ou MSP430F149 (carte d'origine).
 *
 * Les deux boîtiers ont le même brochage. Ce qui change pour le firmware :
 *
 *                        MSP430F149                        MSP430F2618
 *   flash                60 Ko, 0x1100-0xFFFF              116 Ko, 0x3100-0x1FFFF (adresses de 20 bits)
 *   RAM                  2 Ko, 0x0200-0x09FF               8 Ko, 0x1100-0x30FF
 *   liaisons série       USART0 (SPI écran), USART1 (HF)   USCI_B0 (SPI écran), USCI_A1 (HF), USCI_A0 (prise DIN)
 *   envoi à l'écran      octet par octet, par le programme par le contrôleur DMA, sans le processeur
 *   dessin de l'écran    bandes de 6 lignes                bandes de 30 lignes (une ligne de texte), deux tampons
 *   décalages            un bit par instruction            jusqu'à 4 bits par instruction
 *   chargeur             Multiplex, en 0x1000              OpenRoyal, en 0xF000 (boot/)
 *
 * MCU_F2618 vaut 1 ou 0. Il vient du compilateur sur la radio (-mmcu) et de l'option MCU des Makefile sur PC.
 */
#ifndef MCU_H
#define MCU_H

#ifndef MCU_F2618
#if defined(__MSP430F149__)
#define MCU_F2618 0
#else
#define MCU_F2618 1
#endif
#endif

#endif
