// client.c
// Client de chat UDP
// Usage : ./client <ip_serveur> <port_serveur> <nom_utilisateur>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define TAILLE_MSG 512
#define TAILLE_NOM 32

static int socket_client = -1;
static struct sockaddr_in adresse_serveur;
static char nom_utilisateur[TAILLE_NOM];

// Fonction pour fermer le client proprement
static void quitter_proprement(int code) {
    if (socket_client >= 0) close(socket_client);
    exit(code);
}

// Envoyer QUIT avant de quitter
static void envoyer_quit_et_quitter(int code) {
    if (socket_client >= 0) {
        sendto(socket_client, "QUIT", 4, 0, (struct sockaddr*)&adresse_serveur, sizeof(adresse_serveur));
    }
    quitter_proprement(code);
}

// Gestion de Ctrl+C
static void gestion_sigint(int signal) {
    (void)signal;
    printf("\n[client] Fermeture, envoi de QUIT...\n");
    envoyer_quit_et_quitter(0);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <ip_serveur> <port_serveur> <nom_utilisateur>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *ip_serveur = argv[1];
    int port_serveur = atoi(argv[2]);
    strncpy(nom_utilisateur, argv[3], TAILLE_NOM-1);
    nom_utilisateur[TAILLE_NOM-1] = '\0';

    signal(SIGINT, gestion_sigint);

    // Création du socket UDP
    socket_client = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_client < 0) { perror("socket"); exit(EXIT_FAILURE); }

    memset(&adresse_serveur, 0, sizeof(adresse_serveur));
    adresse_serveur.sin_family = AF_INET;
    if (inet_pton(AF_INET, ip_serveur, &adresse_serveur.sin_addr) != 1) {
        perror("inet_pton");
        quitter_proprement(1);
    }
    adresse_serveur.sin_port = htons(port_serveur);

    // Envoyer HELLO
    char hello[TAILLE_MSG];
    snprintf(hello, sizeof(hello), "HELLO:%s", nom_utilisateur);
    if (sendto(socket_client, hello, strlen(hello), 0, (struct sockaddr*)&adresse_serveur, sizeof(adresse_serveur)) < 0) {
        perror("sendto HELLO");
        quitter_proprement(1);
    }

    printf("[client] Connecté en tant que '%s' au serveur %s:%d\n", nom_utilisateur, ip_serveur, port_serveur);
    printf("> ");
    fflush(stdout);

    // Boucle principale : select() sur stdin et socket
    fd_set readfds;
    int maxfd = socket_client > STDIN_FILENO ? socket_client : STDIN_FILENO;

    char message[TAILLE_MSG + 1];
    for (;;) {
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        FD_SET(socket_client, &readfds);

        int rv = select(maxfd + 1, &readfds, NULL, NULL, NULL);
        if (rv < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }

        // Réception d'un message du serveur
        if (FD_ISSET(socket_client, &readfds)) {
            struct sockaddr_in source;
            socklen_t taille = sizeof(source);
            ssize_t recu = recvfrom(socket_client, message, TAILLE_MSG, 0, (struct sockaddr*)&source, &taille);
            if (recu < 0) { perror("recvfrom"); continue; }
            message[recu] = '\0';
            printf("\r%s\n> ", message);
            fflush(stdout);
        }

        // Lecture clavier
        if (FD_ISSET(STDIN_FILENO, &readfds)) {
            if (!fgets(message, TAILLE_MSG, stdin)) {
                printf("\n[client] stdin fermé, quitte.\n");
                envoyer_quit_et_quitter(0);
            }
            size_t len = strlen(message);
            if (len > 0 && message[len-1] == '\n') message[len-1] = '\0';

            if (strcmp(message, "/quit") == 0) {
                sendto(socket_client, "QUIT", 4, 0, (struct sockaddr*)&adresse_serveur, sizeof(adresse_serveur));
                printf("[client] QUIT envoyé, sortie.\n");
                envoyer_quit_et_quitter(0);
            } else if (strlen(message) > 0) {
                sendto(socket_client, message, strlen(message), 0, (struct sockaddr*)&adresse_serveur, sizeof(adresse_serveur));
            }
            printf("> ");
            fflush(stdout);
        }
    }

    quitter_proprement(0);
    return 0;
}
