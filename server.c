// serveur.c
// Serveur de chat UDP
// Usage : ./serveur <port>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define TAILLE_MSG 512
#define TAILLE_NOM 32

// Structure pour stocker un client
typedef struct {
    struct sockaddr_in adresse;
    char nom[TAILLE_NOM];
} client_t;

static int socket_serveur = -1;
static client_t *liste_clients = NULL;
static size_t nb_clients = 0;

// Fonction pour fermer proprement le serveur
static void quitter_proprement(int code) {
    if (socket_serveur >= 0) close(socket_serveur);
    free(liste_clients);
    printf("\n[serveur] Arrêt propre.\n");
    exit(code);
}

// Gestion du signal Ctrl+C
static void gestion_sigint(int signal) {
    (void)signal;
    quitter_proprement(0);
}

// Vérifie si deux adresses sont identiques
static int meme_adresse(const struct sockaddr_in *a, const struct sockaddr_in *b) {
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

// Cherche l’index d’un client dans la liste
static int index_client(const struct sockaddr_in *adresse) {
    for (size_t i = 0; i < nb_clients; ++i) {
        if (meme_adresse(&liste_clients[i].adresse, adresse)) return (int)i;
    }
    return -1;
}

// Ajouter un client à la liste
static void ajouter_client(const struct sockaddr_in *adresse, const char *nom) {
    if (index_client(adresse) != -1) return; // déjà présent
    client_t *tmp = realloc(liste_clients, (nb_clients + 1) * sizeof(client_t));
    if (!tmp) {
        perror("[serveur] realloc");
        return;
    }
    liste_clients = tmp;
    liste_clients[nb_clients].adresse = *adresse;
    strncpy(liste_clients[nb_clients].nom, nom, TAILLE_NOM-1);
    liste_clients[nb_clients].nom[TAILLE_NOM-1] = '\0';
    nb_clients++;
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &adresse->sin_addr, ip, sizeof(ip));
    printf("[serveur] %s (%s:%d) connecté.\n", nom, ip, ntohs(adresse->sin_port));
}

// Supprimer un client de la liste
static void supprimer_client(size_t idx) {
    if (idx >= nb_clients) return;
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &liste_clients[idx].adresse.sin_addr, ip, sizeof(ip));
    printf("[serveur] %s (%s:%d) déconnecté.\n", liste_clients[idx].nom, ip, ntohs(liste_clients[idx].adresse.sin_port));
    if (idx != nb_clients - 1) liste_clients[idx] = liste_clients[nb_clients - 1];
    nb_clients--;
    if (nb_clients == 0) {
        free(liste_clients);
        liste_clients = NULL;
    } else {
        client_t *tmp = realloc(liste_clients, nb_clients * sizeof(client_t));
        if (tmp) liste_clients = tmp;
    }
}

// Envoyer un message à tous les clients sauf l’expéditeur
static void diffuser_message(const char *message, const struct sockaddr_in *expediteur) {
    for (size_t i = 0; i < nb_clients; ++i) {
        if (expediteur && meme_adresse(&liste_clients[i].adresse, expediteur)) continue;
        ssize_t envoye = sendto(socket_serveur, message, strlen(message), 0,
                                (struct sockaddr*)&liste_clients[i].adresse, sizeof(liste_clients[i].adresse));
        if (envoye < 0) perror("[serveur] sendto");
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    int port = atoi(argv[1]);
    if (port <= 0) {
        fprintf(stderr, "Port invalide\n");
        exit(EXIT_FAILURE);
    }

    signal(SIGINT, gestion_sigint);

    // Création du socket UDP
    socket_serveur = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_serveur < 0) { perror("socket"); exit(EXIT_FAILURE); }

    struct sockaddr_in adresse_serveur;
    memset(&adresse_serveur, 0, sizeof(adresse_serveur));
    adresse_serveur.sin_family = AF_INET;
    adresse_serveur.sin_addr.s_addr = INADDR_ANY;
    adresse_serveur.sin_port = htons(port);

    if (bind(socket_serveur, (struct sockaddr*)&adresse_serveur, sizeof(adresse_serveur)) < 0) {
        perror("bind"); quitter_proprement(1);
    }

    printf("[serveur] Serveur UDP en écoute sur le port %d\n", port);

    char message[TAILLE_MSG+1];
    for (;;) {
        struct sockaddr_in adresse_client;
        socklen_t taille_adresse = sizeof(adresse_client);
        ssize_t recu = recvfrom(socket_serveur, message, TAILLE_MSG, 0,
                                (struct sockaddr*)&adresse_client, &taille_adresse);
        if (recu < 0) {
            if (errno == EINTR) continue;
            perror("[serveur] recvfrom");
            continue;
        }
        message[recu] = '\0';

        int idx = index_client(&adresse_client);
        if (strncmp(message, "HELLO:", 6) == 0) {
            ajouter_client(&adresse_client, message + 6);
            char notice[TAILLE_MSG];
            snprintf(notice, sizeof(notice), "*** %s a rejoint le chat ***", message + 6);
            diffuser_message(notice, &adresse_client);
            printf("[serveur] %s\n", notice);
            continue;
        } else if (strcmp(message, "QUIT") == 0) {
            if (idx >= 0) {
                char notice[TAILLE_MSG];
                snprintf(notice, sizeof(notice), "*** %s a quitté le chat ***", liste_clients[idx].nom);
                diffuser_message(notice, &adresse_client);
                supprimer_client((size_t)idx);
            }
            continue;
        } else {
            if (idx < 0) continue; // message d'un client non enregistré
            char format[TAILLE_MSG + TAILLE_NOM + 4];
            snprintf(format, sizeof(format), "%s: %s", liste_clients[idx].nom, message);
            printf("[serveur] %s\n", format);
            diffuser_message(format, &adresse_client);
        }
    }

    quitter_proprement(0);
    return 0;
}
