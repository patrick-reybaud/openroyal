/*
 * OpenRoyal - simulateur PC : faux module ExpressLRS et faux récepteur, pour le dialogue avec les appareils
 * (../devices.c). Inclus par sim.c, après feed().
 *
 * Les réponses suivent ce que fait un module ExpressLRS 4.1.0, relevé dans son code source public :
 * - un paramètre est rendu par morceaux, dont la taille dépend du débit série et de la cadence radio (fake_chunk :
 *   56 octets au mieux, 6 à 115 200 bauds et 250 Hz) ; chaque demande nomme le morceau voulu ;
 * - lire le premier morceau d'une commande la remet au repos ;
 * - une commande répond par son paramètre (étape, délai, texte) ; si la réponse tient en plusieurs morceaux, les
 *   suivants sont rendus aux interrogations ;
 * - écrire le paramètre 0 du module demande sa trame d'état ;
 * - une écriture MSP 0x7C, fonction 0x2D, sous-commande 1 porte une phrase de liaison.
 * Les paramètres sont un échantillon de ceux du module réel, mêmes libellés, mêmes natures.
 */
#ifndef FAKE_DEVICES_H
#define FAKE_DEVICES_H

typedef struct fake_param {
	uint8_t parent, type;
	const char *name;
	const char *options; /* choix d'une liste, ou texte d'une information */
	const char *units;
	uint8_t value, low, high; /* bornes d'un nombre */
} fake_param_s;

static fake_param_s module_params[] = {
	/*  1 : à 115 200 bauds, les cadences au-dessus de 250 Hz sont des choix vides */
	         {0, DEV_SELECTION, "Packet Rate",
	          "50Hz(-115dBm);100Hz Full(-112dBm);150Hz(-112dBm);250Hz(-108dBm);;;D250(-104dBm)", "", 3, 0, 0},
	/*  2 */ {0, DEV_SELECTION, "Telem Ratio", "Std;Off;1:128;1:64;1:32;1:16;1:8;1:4;1:2;Race", " (1:64)", 0, 0, 0},
	/*  3 */ {0, DEV_SELECTION, "Switch Mode", "Wide;Hybrid", "", 0, 0, 0},
	/*  4 */ {0, DEV_SELECTION, "Link Mode", "Normal;MAVLink", "", 0, 0, 0},
	/*  5 */ {0, DEV_SELECTION | DEV_HIDDEN, "Antenna Mode", "Gemini;Ant 1;Ant 2;Switch", "", 0, 0, 0},
	/*  6 */ {0, DEV_SELECTION, "Model Match", "Off;On", " (ID: 00)", 0, 0, 0},
	/*  7 */ {0, DEV_FOLDER, "TX Power", NULL, NULL, 0, 0, 0},
	/*  8 */ {7, DEV_SELECTION, "Max Power", "10;25;50;100", "mW", 3, 0, 0},
	/*  9 */ {7, DEV_SELECTION, "Dynamic", "Off;Dyn;AUX9;AUX10;AUX11;AUX12", "", 0, 0, 0},
	/* 10 */ {7, DEV_SELECTION | DEV_HIDDEN, "Fan Thresh", "10mW;25mW;50mW;100mW;250mW;500mW;1000mW;2000mW;Never", "", 0, 0, 0},
	/* 11 */ {7, DEV_INFO, "100mW 2G4 CE LIMIT", "", NULL, 0, 0, 0},
	/* 12 */ {0, DEV_FOLDER, "WiFi Connectivity", NULL, NULL, 0, 0, 0},
	/* 13 */ {12, DEV_COMMAND, "Enable WiFi", NULL, NULL, 0, 0, 0},
	/* 14 */ {12, DEV_COMMAND, "Enable Rx WiFi", NULL, NULL, 0, 0, 0},
	/* 15 */ {0, DEV_COMMAND, "Bind", NULL, NULL, 0, 0, 0},
	/* 16 */ {0, DEV_INFO, "4.1.0 ISM2G4", "a9d4a9", NULL, 0, 0, 0},
};

static fake_param_s receiver_params[] = {
	/* 1 */ {0, DEV_SELECTION, "Protocol", "CRSF;Inverted CRSF;SBUS;Inverted SBUS;SUMD;DJI RS Pro;HoTT Telemetry;MAVLink", "", 0, 0, 0},
	/* 2 */ {0, DEV_SELECTION, "Tlm Power", "10;25;50;100;MatchTX ", "mW", 3, 0, 0},
	/* 3 */ {0, DEV_UINT8, "Model Id", NULL, "", 12, 0, 63},
	/* 4 */ {0, DEV_COMMAND, "Enter Bind Mode", NULL, NULL, 0, 0, 0},
	/* 5 */ {0, DEV_INFO, "4.1.0 ISM2G4", "a9d4a9", NULL, 0, 0, 0},
};

typedef struct fake_device {
	uint8_t address;
	const char *name;
	fake_param_s *params;
	uint8_t count;
	/* commande en cours */
	uint8_t command, step, next_chunk;
	uint16_t clicked_at;
	const char *info;
} fake_device_s;

static fake_device_s fake_devices[2] = {
	{DEV_ADDRESS_MODULE, "GEPR Nano PA100", module_params, sizeof module_params / sizeof module_params[0], 0, 0, 0, 0, ""},
	{DEV_ADDRESS_RECEIVER, "GEPRC RX", receiver_params, sizeof receiver_params / sizeof receiver_params[0], 0, 0, 0, 0, ""},
};

static unsigned fake_chunk = 56;  /* octets de paramètre par morceau */
/* fake_alive, fake_linked et fake_silent sont dans sim.c : step() s'en sert pour les statistiques de liaison */
static bool fake_wifi;            /* le module est passé en WiFi : il répond encore, sa radio est arrêtée */
static uint8_t fake_flags;        /* refus en attente d'acquittement */
static unsigned fake_clears;
static unsigned fake_drop;        /* réponses à perdre */
static unsigned fake_duplicate;   /* réponses à envoyer deux fois */
static unsigned fake_requests, fake_writes, fake_status_requests;
static char fake_phrase[64];
static uint8_t fake_phrase_target;
static char fake_folder_name[32];

static void fake_reply(const fake_device_s *device, uint8_t type, const uint8_t *payload, unsigned length)
{
	uint8_t frame[64] = {CRSF_ADDRESS_RADIO, device->address};
	if (fake_drop) {
		--fake_drop;
		return;
	}
	memcpy(frame + 2, payload, length);
	feed(type, frame, (uint8_t)(length + 2u));
	if (fake_duplicate) {
		--fake_duplicate;
		feed(type, frame, (uint8_t)(length + 2u));
	}
}

/* Paramètre complet, tel que le module le découpe ensuite : dossier parent, nature, libellé, puis ses données */
static unsigned fake_field(const fake_device_s *device, unsigned id, uint8_t *out)
{
	const fake_param_s *const param = &device->params[id - 1u];
	const uint8_t type = param->type & (uint8_t)~DEV_HIDDEN;
	unsigned at = 0;
	out[at++] = param->parent;
	out[at++] = param->type;
	const char *name = param->name;
	if (type == DEV_FOLDER && device->address == DEV_ADDRESS_MODULE && id == 7) {
		/* nom de dossier qui suit le réglage : « TX Power (100 Dynamic) » */
		static const char *const levels[] = {"10", "25", "50", "100"};
		snprintf(fake_folder_name, sizeof fake_folder_name, "TX Power (%s%s)", levels[device->params[7].value & 3u],
		         device->params[8].value ? " Dynamic" : "");
		name = fake_folder_name;
	}
	strcpy((char *)out + at, name);
	at += (unsigned)strlen(name) + 1u;
	switch (type) {
	case DEV_SELECTION: {
		unsigned last = 0;
		for (const char *c = param->options; *c; ++c)
			if (*c == ';')
				++last;
		strcpy((char *)out + at, param->options);
		at += (unsigned)strlen(param->options) + 1u;
		out[at++] = param->value;
		out[at++] = 0;
		out[at++] = (uint8_t)last;
		out[at++] = 0;
		strcpy((char *)out + at, param->units);
		at += (unsigned)strlen(param->units) + 1u;
		break;
	}
	case DEV_UINT8:
		out[at++] = param->value;
		out[at++] = param->low;
		out[at++] = param->high;
		out[at++] = 0;
		strcpy((char *)out + at, param->units);
		at += (unsigned)strlen(param->units) + 1u;
		break;
	case DEV_COMMAND:
		out[at++] = device->command == id ? device->step : 0;
		out[at++] = 200; /* délai, en centièmes de seconde */
		strcpy((char *)out + at, device->command == id ? device->info : "");
		at += (unsigned)strlen(device->command == id ? device->info : "") + 1u;
		break;
	case DEV_INFO:
		strcpy((char *)out + at, param->options);
		at += (unsigned)strlen(param->options) + 1u;
		break;
	case DEV_FOLDER:
		for (unsigned child = 1; child <= device->count; ++child)
			if (device->params[child - 1u].parent == id)
				out[at++] = (uint8_t)child;
		out[at++] = 0xff;
		break;
	default:
		break;
	}
	return at;
}

/* Rend le morceau `chunk` du paramètre ; renvoie le nombre de morceaux qui restent après lui */
static unsigned fake_send_chunk(const fake_device_s *device, unsigned id, unsigned chunk)
{
	uint8_t data[512], payload[64];
	const unsigned size = fake_field(device, id, data);
	const unsigned chunks = (size + fake_chunk - 1u) / fake_chunk;
	if (chunk >= chunks)
		return 0;
	const unsigned take = size - chunk * fake_chunk < fake_chunk ? size - chunk * fake_chunk : fake_chunk;
	payload[0] = (uint8_t)id;
	payload[1] = (uint8_t)(chunks - chunk - 1u);
	memcpy(payload + 2, data + chunk * fake_chunk, take);
	fake_reply(device, 0x2b, payload, take + 2u);
	return chunks - chunk - 1u;
}

static void fake_command_reply(fake_device_s *device, uint8_t step, const char *info)
{
	device->step = step;
	device->info = info;
	device->next_chunk = fake_send_chunk(device, device->command, 0) ? 1 : 0;
}

static void fake_command(fake_device_s *device, unsigned id, uint8_t request)
{
	const char *const name = device->params[id - 1u].name;
	if (request == DEV_STEP_QUERY && device->command == id && device->next_chunk) {
		/* suite d'une réponse en plusieurs morceaux */
		device->next_chunk = fake_send_chunk(device, id, device->next_chunk) ? (uint8_t)(device->next_chunk + 1u) : 0;
		return;
	}
	if (device->command != id) {
		device->command = (uint8_t)id;
		device->step = DEV_STEP_IDLE;
	}
	const bool wifi = !strncmp(name, "Enable", 6);
	switch (request) {
	case DEV_STEP_CLICK:
		device->clicked_at = now_ms;
		if (wifi)
			fake_command_reply(device, DEV_STEP_ASK, "Enter WiFi Update?");
		else
			fake_command_reply(device, DEV_STEP_RUNNING, "Binding...");
		break;
	case DEV_STEP_CONFIRM:
		if (wifi) {
			fake_command_reply(device, DEV_STEP_RUNNING, "WiFi Running...");
			fake_wifi = true;
		}
		break;
	case DEV_STEP_CANCEL:
		fake_command_reply(device, DEV_STEP_IDLE, "");
		fake_wifi = false;
		break;
	case DEV_STEP_QUERY:
		if (wifi)
			fake_command_reply(device, device->step, device->info);
		/* Appairage : une interrogation venue moins de 2 s après le lancement reste sans réponse, la suivante
		 * rend la commande au repos */
		else if ((uint16_t)(now_ms - device->clicked_at) > 2000u)
			fake_command_reply(device, DEV_STEP_IDLE, "");
		break;
	default:
		break;
	}
}

static void fake_request(const uint8_t *frame)
{
	const uint8_t type = frame[2], destination = frame[3];
	const uint8_t *const payload = frame + 5;
	++fake_requests;
	if (frame[4] != CRSF_ADDRESS_RADIO)
		++bad_frames;
	if (type == 0x7c) { /* écriture MSP : phrase de liaison */
		const unsigned length = payload[1] - 1u;
		uint8_t checksum = 0;
		for (unsigned i = 1; i < 4u + length; ++i)
			checksum ^= payload[i];
		if (payload[0] != 0x30 || payload[2] != 0x2d || payload[3] != 0x01 || checksum != payload[4u + length]
		    || frame[1] != length + 9u)
			++bad_frames;
		else if (!fake_silent && (destination == DEV_ADDRESS_MODULE || fake_linked)) {
			memcpy(fake_phrase, payload + 4, length);
			fake_phrase[length] = '\0';
			fake_phrase_target = destination;
		}
		return;
	}
	if (fake_silent)
		return;
	for (unsigned index = 0; index < 2; ++index) {
		fake_device_s *const device = &fake_devices[index];
		if (device->address == DEV_ADDRESS_RECEIVER && !fake_linked)
			continue;
		if (destination != device->address && !(type == 0x28 && destination == 0))
			continue;
		if (type == 0x28) {
			uint8_t info[64];
			const unsigned name = (unsigned)strlen(device->name) + 1u;
			memcpy(info, device->name, name);
			memcpy(info + name, "ELRS\0\0\0\0\0\4\1\0", 12);
			info[name + 12u] = device->count;
			info[name + 13u] = 0;
			fake_reply(device, 0x29, info, name + 14u);
		} else if (type == 0x2c) {
			const unsigned id = payload[0];
			if (id >= 1 && id <= device->count) {
				if ((device->params[id - 1u].type & (uint8_t)~DEV_HIDDEN) == DEV_COMMAND && payload[1] == 0
				    && device->command == id) {
					device->step = DEV_STEP_IDLE;
					device->info = "";
				}
				fake_send_chunk(device, id, payload[1]);
			}
		} else if (type == 0x2d) {
			const unsigned id = payload[0];
			++fake_writes;
			if (id == 0 && device->address == DEV_ADDRESS_MODULE) {
				/* état du module : trames rejetées, trames correctes, indicateurs, avertissement */
				uint8_t state[32] = {0, 0, 250, (uint8_t)((fake_linked ? DEV_FLAG_CONNECTED : 0) | fake_flags)};
				const char *const message = fake_flags & DEV_FLAG_REFUSED ? "Not while connected" : "";
				++fake_status_requests;
				--fake_writes;
				strcpy((char *)state + 4, message);
				fake_reply(device, 0x2e, state, 5u + (unsigned)strlen(message) + 1u); /* un octet indéfini suit le texte */
			} else if (id == 0x2e && device->address == DEV_ADDRESS_MODULE) {
				fake_flags = 0; /* refus acquitté */
				++fake_clears;
				--fake_writes;
			} else if (id >= 1 && id <= device->count) {
				fake_param_s *const param = &device->params[id - 1u];
				const uint8_t kind = param->type & (uint8_t)~DEV_HIDDEN;
				if (kind == DEV_COMMAND)
					fake_command(device, id, payload[1]);
				else if (device->address == DEV_ADDRESS_MODULE && id == 3 && fake_linked)
					fake_flags |= DEV_FLAG_REFUSED; /* « Switch Mode » ne se change pas récepteur lié */
				else if (kind == DEV_SELECTION || kind == DEV_UINT8)
					param->value = payload[1];
			}
		}
	}
}

#endif
