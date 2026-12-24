/*
 * OpenRoyal - protocole du chargeur, sur la liaison série de la prise multifonction (USCI_A0 : P3.4 émission,
 * P3.5 réception), 8 bits sans parité, 19 200 bauds à l'entrée dans le chargeur.
 * L'outil PC tools/openroyal_flash.py reprend ces valeurs.
 *
 * Dialogue : une demande du PC, une réponse de la radio, jamais deux demandes à la suite.
 *
 *   demande : A5  commande  longueur (2 octets)  données  CRC (2 octets)
 *   réponse : 5A  état      longueur (2 octets)  données  CRC (2 octets)
 *
 * Les nombres sont rangés octet de poids faible en premier. Le CRC-16 (polynôme 0x1021, départ 0xFFFF, celui des
 * enregistrements d'OpenRoyal) couvre tout ce qui suit le premier octet. Une demande dont le CRC est faux ou dont
 * un octet tarde plus de 100 ms est abandonnée : la radio répond BOOT_BAD_FRAME ou se tait, et attend la suivante.
 */
#ifndef BOOT_PROTOCOL_H
#define BOOT_PROTOCOL_H

#define BOOT_PROTOCOL 1 /* version de ce protocole */
#define BOOT_VERSION  1 /* version du chargeur */

#define BOOT_SOF_REQUEST 0xA5
#define BOOT_SOF_REPLY   0x5A
#define BOOT_DATA_MAX    256 /* octets de flash par demande de lecture ou d'écriture */

enum {
	/* Sans donnée. Réponse : « OR », protocole, version du chargeur, identifiant de la puce (2 octets, tels que lus
	 * en 0x0FF0), début du chargeur (4 octets), début des réglages et modèles (4), fin de la flash (4),
	 * 1 si une application est présente, état de l'horloge (BOOT_CLOCK_...). */
	BOOT_INFO = 0x01,
	/* Adresse (4 octets) : efface le segment de 512 octets qui la contient, puis contrôle qu'il est vierge. */
	BOOT_ERASE = 0x02,
	/* Adresse (4 octets), puis 1 à BOOT_DATA_MAX octets : les écrit et les relit. La zone doit être vierge. */
	BOOT_WRITE = 0x03,
	/* Adresse (4 octets), nombre (2 octets, 1 à BOOT_DATA_MAX). Réponse : les octets lus. */
	BOOT_READ = 0x04,
	/* Adresse (4 octets), nombre (4 octets). Réponse : CRC-16 de la zone (2 octets). */
	BOOT_CRC = 0x05,
	/* Diviseur (2 octets) et modulation (1 octet, registre UCAxMCTL) pour une horloge de 8 MHz. La réponse part au
	 * débit en cours, le suivant vaut dès qu'elle est sortie. Sans demande valable au nouveau débit pendant 2 s,
	 * le chargeur revient à 19 200 bauds. */
	BOOT_BAUD = 0x06,
	/* Sans donnée : redémarre sur l'application, cordon branché ou non. */
	BOOT_RUN = 0x07,
	/* Diviseur (2 octets), modulation (1 octet), options (1 octet) : relie la prise multifonction au module HF,
	 * octet pour octet dans les deux sens, au débit donné. Après la réponse, plus aucune commande n'est comprise :
	 * on en sort par l'interrupteur marche/arrêt. */
	BOOT_BRIDGE = 0x08,
	/* Diviseur (2 octets), modulation (1 octet), options (1 octet), puis 0 à BOOT_MODULE_MAX octets : met le module HF
	 * sous tension, lui envoie ces octets au débit donné et rend ce qu'il répond dans les 300 ms qui suivent
	 * (BOOT_DATA_MAX octets au plus). Avec MODULE_OFF, coupe seulement son alimentation. Le module reste sous
	 * tension jusqu'à la sortie du chargeur : c'est aussi le moyen de le laisser 60 s sans rien lui envoyer, délai
	 * après lequel un module ExpressLRS ouvre son point d'accès WiFi. */
	BOOT_MODULE = 0x09,
};

#define BOOT_MODULE_MAX 64 /* octets envoyés au module par une demande BOOT_MODULE */
#define MODULE_OFF      0x01

/* État de l'horloge rendu par BOOT_INFO */
#define BOOT_CLOCK_CRYSTAL 0x01 /* le quartz de 8 MHz est en service (sinon : oscillateur interne à 8 MHz) */
#define BOOT_CLOCK_FAULT   0x02 /* le défaut d'oscillateur reste levé : MCLK est retenue sur l'oscillateur interne */

/* Options de BOOT_BRIDGE */
#define BRIDGE_POWER 0x01 /* module HF sous tension (HF_EN à l'état haut) */
#define BRIDGE_CYCLE 0x02 /* coupe d'abord son alimentation une demi-seconde : le module redémarre */

/* État d'une réponse */
enum {
	BOOT_OK = 0,
	BOOT_BAD_FRAME = 1,   /* CRC faux ou longueur impossible */
	BOOT_BAD_COMMAND = 2, /* commande inconnue ou données de mauvaise longueur */
	BOOT_BAD_RANGE = 3,   /* adresse hors de ce que le chargeur accepte */
	BOOT_BAD_FLASH = 4,   /* relecture différente de ce qui devait être écrit, ou segment non vierge après effacement */
	BOOT_NO_APP = 5,      /* pas d'application à démarrer */
};

/* Diviseur et modulation de 19 200 bauds à 8 MHz (notice de la famille, tableau des débits de l'USCI) */
#define BOOT_BAUD_DIVIDER    416
#define BOOT_BAUD_MODULATION 0x0C /* UCBRS = 6 */

#endif
