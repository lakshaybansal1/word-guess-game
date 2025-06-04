/*
Author: Lakshay Bansal
Part4 {Word Without fRIEND}
Implememnt word guessing game on web server 
*/


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <sys/socket.h>
#include <netdb.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>



#define PORT "8000"  // This is used to create a socket and bind it to a specific port.
#define BUFFER_SIZE 1024 // Max buffer sizee of bytes the buffer can hold.
#define WORD_LENGTH 40  // Validation or limiting user input
#define RESPONSE_404 "HTTP/1.1 404 Not Found\r\nContent-Length: 13\r\n\r\n404 Not Found\n"  // tHE HTTP  response for a "404 Not Found" error.


// This response for a successful request with a status of "200 OK".
// This resonse includes the HTTP status lines, content type header specifying HTML
#define RESPONSE_200 "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=UTF-8\r\n\r\n" 



//structures of wordlistnode.
typedef struct wordListNode {
    char word[WORD_LENGTH];
    struct wordListNode *next;
} WordListNode;

//structures of gamelistnode.
typedef struct gameListNode {
    char word[WORD_LENGTH];
    bool found;
    struct gameListNode *next;
} GameListNode;

// Globals for dictionary, game state and server socket.
WordListNode *dictionaryRoot = NULL;
GameListNode *gameRoot = NULL;
char masterWord[WORD_LENGTH];  // Master Word for the game.
int server_socket;  // server socket file descriptor.

// Function prototypes
void *handle_request(void *arg);  // Handle HTTP requests.
int setup_server();        // set up the server socket.
void loadDictionary(const char *filename); // loads dictionary.
void handleGame_NewGame();    // Start a new game. 
void handleGame_ExistingGame(const char *guess);  // process guess in the existing game. 
void handleGame_Winner(char *responseBuffer); // handle gamwining logic.
void displayWorld(char *responseBuffer);  // display game state as html.
void parseURL(const char *url, char *guess); // extracts the guess from the url.
bool isGameOver();   // checks if all words are found.
void cleanupGameNodes();  // free game list mmemory.
void cleanupDictionaryNodes();  // free dictionary list memory.
void cleanupMemory();   // clean up all allocates memory.
void calculateLetterDistribution(const char *word, int distribution[26]); // calculate the frequency of letters.
bool isValidWord(const int masterDistribution[26], const int wordDistribution[26]); // validate word against letter distribution.
void handle_sigint(int sig);  // shutdown on ctlr+c


// Main Functions: Initializes server, loads dictionary, and handles requests.
int main(int argc, char *argv[]) {
    const char *defaultDictionary = "2of12.txt";  // dictionary file.
    const char *dictionaryFile = (argc == 2) ? argv[1] : defaultDictionary;

    // Check if the dictionary file exists or acccessible. 
    FILE *file = fopen(dictionaryFile, "r");
    if (!file) {
        fprintf(stderr, "Error: Cannot open dictionary file: %s\n", dictionaryFile);
        exit(1);
    }
    fclose(file);

    loadDictionary(dictionaryFile);  // Load dictionary.
    server_socket = setup_server(); // confiure the server socket. 
  
    // set up a signal handler 
    signal(SIGINT, handle_sigint);  // Graceful shutdown on Ctrl+C
    printf("Server running on port %s, using dictionary: %s\n", PORT, dictionaryFile);

   // Main server loop: Accept and handle client connections.
    while (1) {
        struct sockaddr_storage client_addr;
        socklen_t addr_size = sizeof(client_addr);
        int client_socket = accept(server_socket, (struct sockaddr *)&client_addr, &addr_size);

        if (client_socket == -1) {
            perror("accept");
            continue;
        }

        pthread_t tid;
        int *client_sock_ptr = malloc(sizeof(int));
        *client_sock_ptr = client_socket;
        pthread_create(&tid, NULL, handle_request, client_sock_ptr);
        pthread_detach(tid);
    }

    return 0;
}

// functions to load dictionary from a file .
void loadDictionary(const char *filename) {
    FILE *file = fopen(filename, "r");
    if (!file) {
        fprintf(stderr, "Error: Cannot open dictionary file: %s\n", filename);
        exit(1);
    }

    char line[WORD_LENGTH];
    WordListNode *current = NULL;

  // Read each line from the dicionary file.
    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = '\0';  // Strip newline characters.

        WordListNode *newNode = malloc(sizeof(WordListNode));
        if (!newNode) {
            fprintf(stderr, "Error: Memory allocation failed for dictionary node.\n");
            fclose(file);
            exit(1);
        }

        strncpy(newNode->word, line, WORD_LENGTH);
        newNode->next = NULL;

        if (!dictionaryRoot) {
            dictionaryRoot = newNode;  // Set root if dictionary is empty.
        } else {
            current->next = newNode; // Append to the end.
        }
        current = newNode;
    }

    fclose(file);  // Here the dictionary file closed.
}

//  function to Handle HTTP requests.
void *handle_request(void *arg) {
    int client_socket = *(int *)arg; // rettrive client socket from argument.
    free(arg); // free memory .

    char buffer[BUFFER_SIZE];  // before store  for incoming requests.
    ssize_t bytes_read = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_read <= 0) {
        close(client_socket);  // close the connection if no data is recieved. 
        return NULL;
    }

    buffer[bytes_read] = '\0';  // null terminate. 
    printf("Received request: %s\n", buffer);

    // Parse HTTP request.
    char *method = strtok(buffer, " ");
    char *url = strtok(NULL, " ");
    if (!method || !url || strcmp(method, "GET") != 0) {
        // Respond With 404  if the meethod is not get or URL is invavlid .
         printf("Invalid method or URL: %s %s\n", method ? method : "(null)", url ? url : "(null)");
        send(client_socket, RESPONSE_404, strlen(RESPONSE_404), 0);
        close(client_socket);
        return NULL;
    }

    char responseBuffer[BUFFER_SIZE * 10] = {0};  // Buffer for HTTP  response.


   // Handle game logic.
    if (strstr(url, "?move=")) {
        char guess[WORD_LENGTH];
        parseURL(url, guess);  // Extract the player's guesss.
         printf("Player guessed: %s\n", guess);
        handleGame_ExistingGame(guess);  // Process the guess.

        if (isGameOver()) {
            handleGame_Winner(responseBuffer); // Game won, send winner response.
        } else {
            displayWorld(responseBuffer); // Update game state.
        }
    } else if (strcmp(url, "/words") == 0) {
        handleGame_NewGame(); // Start a new game.
        displayWorld(responseBuffer); // Display the game board.
    } else {
        snprintf(responseBuffer, sizeof(responseBuffer), RESPONSE_404); // Respod with 404.
    }

    send(client_socket, responseBuffer, strlen(responseBuffer), 0); // Send the HTTP response.
    close(client_socket);
    return NULL;
}

// Handle a new game
void handleGame_NewGame() {
    cleanupGameNodes();  // Free previous game state by freeing memory.

    WordListNode *current = dictionaryRoot;
    // count the number of words in the dictionary linked lists
    int wordCount = 0;
    while (current) {
        wordCount++;
        current = current->next;
    }

  // choose a  random word index as the master word for the new game.
    int randomIndex = rand() % wordCount;
    current = dictionaryRoot;
    for (int i = 0; i < randomIndex; i++) {
        current = current->next;
    }
    strncpy(masterWord, current->word, WORD_LENGTH); // set the master word.
 
     printf("New Game Started! Master Word: %s\n", masterWord);


    int masterDistribution[26];
    calculateLetterDistribution(masterWord, masterDistribution);
    current = dictionaryRoot; // create a lists of valid words that guess in the game.
    while (current) {
        int wordDistribution[26];
        calculateLetterDistribution(current->word, wordDistribution);

        if (isValidWord(masterDistribution, wordDistribution)) {
            GameListNode *newNode = malloc(sizeof(GameListNode));
            strncpy(newNode->word, current->word, WORD_LENGTH);
            newNode->found = false;
            newNode->next = gameRoot;
            gameRoot = newNode;
        }
        current = current->next;
    }
}
 
 // handle an existing game guessing  word found or not, valid or invalid.
void handleGame_ExistingGame(const char *guess) {
    bool isCorrect = false;

    if (strlen(guess) == 0 || strlen(guess) >= WORD_LENGTH) {
        printf("Error: Invalid guess length.\n");
        return;
    }

    for (size_t i = 0; i < strlen(guess); i++) {
        if (!isalpha(guess[i])) {
            printf("Error: Invalid character in guess: %c\n", guess[i]);
            return;
        }
    }

    // Check if the guess matches any valid word
    GameListNode *current = gameRoot;
    while (current) {
        if (strcmp(current->word, guess) == 0) {
            if (!current->found) {
                current->found = true;  // Mark the word as found
                isCorrect = true;
                break;
            } else {
                printf("Error: Word already found: %s\n", guess);
                return;
            }
        }
        current = current->next;
    }

    if (isCorrect) {
        printf("Valid guess: %s\n", guess); //print if the guess is valid
    } else {
        printf("Invalid guess: %s\n", guess);// print if the guess is invalid
    }
}


// Handle game winner.
void handleGame_Winner(char *responseBuffer) {

    // Build an Html response to congratulate the player for winning.
    snprintf(responseBuffer, BUFFER_SIZE * 10,
             "%s<html><head><style>"
             "body { font-family: Arial, sans-serif; text-align: center; background-color: #f4f4f9; margin: 0; padding: 0; }"
             "h1 { color: #4caf50; font-size: 3rem; margin-top: 50px; }"
             "p { font-size: 1.5rem; color: #333; }"
             "a { display: inline-block; margin-top: 20px; padding: 10px 20px; font-size: 1.2rem; color: white; background-color: #007bff; text-decoration: none; border-radius: 5px; }"
             "a:hover { background-color: #0056b3; }"
             ".container { margin: auto; width: 80%%; max-width: 600px; padding: 20px; background-color: white; box-shadow: 0 4px 10px rgba(0, 0, 0, 0.1); border-radius: 10px; }"
             "</style></head><body>"
             "<div class='container'>"
             "<h1>Congratulations! 🎉</h1>"
             "<p>You decrypted all the words and completed the game!</p>"
             "<a href=\"/words\">Play Again</a>"
             "</div>"
             "</body></html>",
             RESPONSE_200);
}

// Parse the URL to extract the player's guess.
void parseURL(const char *url, char *guess) {
    // Locate the "?move=" parameter in the url
    char *moveParam = strstr(url, "?move=");
    if (moveParam) {
        // Extract the value after "?move=" and store it in 'guess'.
        sscanf(moveParam, "?move=%39s", guess);
    }
}

// Check if the game is over.
bool isGameOver() {
    GameListNode *current = gameRoot;
    // Iterate trough the game list to check if all words are found.
    while (current) {
        if (!current->found) {
            return false;  // Game is not over if any word is unfound.
        }
        current = current->next;
    }
    return true; // All words are found, So game is over.
}

// Display the game board as an HTML page.
void displayWorld(char *responseBuffer) {
    // Initialize the game board buffer
    char gameBoard[BUFFER_SIZE * 5] = {0};
    int foundWords = 0;  // Counter for found words.
    int notFoundWords = 0;  // Counter for not-found words.

    // Construct the HTML page and some CSS for styling.
    strcat(gameBoard, "<html><head><style>");
    strcat(gameBoard, "body { font-family: Arial, sans-serif; margin: 20px; text-align: center; background-color: #f4f4f9; color: #333; }");
    strcat(gameBoard, "h1 { color: #4CAF50; }");
    strcat(gameBoard, ".letters { font-size: 18px; margin-bottom: 20px; }");
    strcat(gameBoard, ".game-word { font-size: 24px; margin-bottom: 20px; }");
    strcat(gameBoard, ".stats { font-size: 18px; margin-bottom: 20px; }");
    strcat(gameBoard, ".found { color: #4CAF50; }");
    strcat(gameBoard, ".not-found { color: #F44336; }");
    strcat(gameBoard, "form { margin-top: 20px; }");
    strcat(gameBoard, "input[type='text'] { padding: 10px; font-size: 16px; width: 200px; margin-right: 10px; }");
    strcat(gameBoard, "input[type='submit'] { padding: 10px; font-size: 16px; background-color: #007BFF; color: white; border: none; border-radius: 5px; }");
    strcat(gameBoard, "input[type='submit']:hover { background-color: #0056b3; cursor: pointer; }");
    strcat(gameBoard, "</style></head><body>");

    // Header for the game page.
    strcat(gameBoard, "<h1>Word Guessing Game</h1>");

    // All the available letters display.
    strcat(gameBoard, "<div class='letters'><strong>Available Letters:</strong> ");
    int letterDistribution[26] = {0};
    calculateLetterDistribution(masterWord, letterDistribution);
    for (int i = 0; i < 26; i++) {
        if (letterDistribution[i] > 0) {
            char letter[4];
            snprintf(letter, sizeof(letter), "%c ", 'A' + i);
            strcat(gameBoard, letter);
        }
    }
    strcat(gameBoard, "</div><hr>");

    // Word progress display.
    strcat(gameBoard, "<div class='game-word'><strong>Word Progress:</strong> ");
    GameListNode *current = gameRoot;
    while (current) {
        if (current->found) {
            strcat(gameBoard, current->word);
            strcat(gameBoard, " ");
            foundWords++;
        } else {
            for (size_t i = 0; i < strlen(current->word); i++) {
                strcat(gameBoard, "_");
            }
            strcat(gameBoard, " ");
            notFoundWords++;
        }
        current = current->next;
    }
    strcat(gameBoard, "</div>");

    // Display the game stats.
    strcat(gameBoard, "<div class='stats'>");
    char stats[128];
    snprintf(stats, sizeof(stats),
             "Found Words: <span class='found'>%d</span> | Not Found Words: <span class='not-found'>%d</span>",
             foundWords, notFoundWords);
    strcat(gameBoard, stats);
    strcat(gameBoard, "</div><hr>");

    // Form for user input.
    strcat(gameBoard, "<form action='/words' method='get'>");
    strcat(gameBoard, "<label for='move'>Your Guess:</label>");
    strcat(gameBoard, "<input type='text' id='move' name='move' maxlength='40' autofocus>");
    strcat(gameBoard, "<input type='submit' value='Submit'>");
    strcat(gameBoard, "</form>");

    // End of the HTML document.
    strcat(gameBoard, "</body></html>");

    // Combine the HTTP response header and game board.
    snprintf(responseBuffer, BUFFER_SIZE * 10, "%s%s", RESPONSE_200, gameBoard);
}



// Cleanup game nodes.
void cleanupGameNodes() {
    while (gameRoot) {
        GameListNode *temp = gameRoot;
        gameRoot = gameRoot->next;
        free(temp);
    }
}

// Cleanup dictionary nodes.
void cleanupDictionaryNodes() {
    while (dictionaryRoot) {
        WordListNode *temp = dictionaryRoot;
        dictionaryRoot = dictionaryRoot->next;
        free(temp);
    }
}

// Cleanup memory.
void cleanupMemory() {
    cleanupGameNodes();
    cleanupDictionaryNodes();
}

// Signal handler for graceful shutdown.
void handle_sigint(int sig) {
    printf("\nShutting down server...\n");
    close(server_socket);
    cleanupMemory();
    exit(0);
}

// Calculate letter distribution.
void calculateLetterDistribution(const char *word, int distribution[26]) {
    memset(distribution, 0, 26 * sizeof(int));
    for (int i = 0; word[i]; i++) {
        if (isalpha((unsigned char)word[i])) {
            distribution[toupper((unsigned char)word[i]) - 'A']++;
        }
    }
}

// Check if a word is valid.
bool isValidWord(const int masterDistribution[26], const int wordDistribution[26]) {
    for (int i = 0; i < 26; i++) {
        if (wordDistribution[i] > masterDistribution[i]) {
            return false;
        }
    }
    return true;
}

// Setup server socket.
// This function intializes and configure the server's.
int setup_server() {
    struct addrinfo hints = {0}, *res;
    
    // Initialize the hints structure to specify the desired socket.
    hints.ai_family = AF_INET; // uSE IPV4 addresses.
    hints.ai_socktype = SOCK_STREAM; 
    hints.ai_flags = AI_PASSIVE; // alow blinding to any local address.

   // resolve address and port.
    if (getaddrinfo(NULL, PORT, &hints, &res) != 0) {
        perror("getaddrinfo");
        exit(1);
    }
   
   // create the server socket .
    int server_socket = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (server_socket == -1) {
        perror("socket");
        freeaddrinfo(res);
        exit(1);
    }
  
  // configure the socket to reuse the addess immediately after shutdown.
    int yes = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int)) == -1) {
        perror("setsockopt");
        close(server_socket);
        freeaddrinfo(res);
        exit(1);
    }
 // Bind ther server socket
    if (bind(server_socket, res->ai_addr, res->ai_addrlen) == -1) {
        perror("bind");
        close(server_socket);
        freeaddrinfo(res);
        exit(1);
    }
 // free allocated addres info structure as it's no longer needed
    freeaddrinfo(res);
// Listening for incoming connections 
    if (listen(server_socket, 10) == -1) {
        perror("listen");
        close(server_socket);
        exit(1);
    }
   // Return the server socket file
    return server_socket;
}
