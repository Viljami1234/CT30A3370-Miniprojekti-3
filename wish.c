#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>

// Vapautetaan hakupolulle ja hakupolkutaulukolle varattu muisti
void free_shell_path(char **shell_path) {
	for (int i = 0; shell_path[i] != NULL; i++) {
		free(shell_path[i]);
	}

	free(shell_path);
}

int main(int argc, char *argv[]) {
	char *line = NULL;
	size_t capacity = 0;
	char **shell_path = malloc(2 * sizeof(char *));

	if (shell_path != NULL) {
		shell_path[0] = malloc(strlen("/bin") + 1);
		shell_path[1] = NULL;
	}

	if (shell_path == NULL || shell_path[0] == NULL) {
		char error_message[30] = "Memory allocation failed\n";
		write(STDERR_FILENO, error_message, strlen(error_message));
		free(shell_path);
		exit(1);
	}

	strcpy(shell_path[0], "/bin");

	// Tarkastaa luetaanko komennot käyttäjän syötteestä vai tiedostosta
	FILE *input = stdin;

	if (argc > 2) {
		char error_message[30] = "Too many arguments\n";
		write(STDERR_FILENO, error_message, strlen(error_message));
		free_shell_path(shell_path);
		exit(1);
	}

	if (argc == 2) {
		input = fopen(argv[1], "r");

		if (input == NULL) {
			char error_message[30] = "Cannot open batch file\n";
			write(STDERR_FILENO, error_message, strlen(error_message));
			free_shell_path(shell_path);
			exit(1);
		}
	}

	// Keehotteen tulostaminen (fflush) mahdollistaa kehotteen tulostuksen ennen käyttäjän syötettä
	while (1) {
		if (input == stdin) {
			printf("wish> ");
			fflush(stdout);
		}

		if (getline(&line, &capacity, input) == -1) {
			free(line);
			free_shell_path(shell_path);

			// feof tarkastaa päättyikö syöte
			int file_end = feof(input);

			if (input != stdin) {
				fclose(input);
			}

			if (file_end) {
				exit(0);
			}

			char error_message[30] = "Reading input failed\n";
			write(STDERR_FILENO, error_message, strlen(error_message));
			exit(1);
		}

		// Erotellaan nuo samanaikaisesti suoritettavat kommentit toisistaan
		int process_count = 0;
		int exit_requested = 0;
		char *saveptr = NULL;
		char *command = strtok_r(line, "&", &saveptr);

		for (; command != NULL; command = strtok_r(NULL, "&", &saveptr)) {

			// Uudelleenohjausoperaattorin tunnistus komennosta ja erotellaan tulostustiedoston nimi
			char *output_file = NULL;
			int redirection_count = 0;
			size_t redirect_pos = 0;

			for (size_t i = 0; command[i] != '\0'; i++) {
				if (command[i] == '>') {
					redirection_count++;
					redirect_pos = i;
				}
			}

			if (redirection_count > 1) {
				char error_message[30] = "Invalid redirection\n";
				write(STDERR_FILENO, error_message, strlen(error_message));
				continue;
			}

			if (redirection_count == 1) {
				command[redirect_pos] = '\0';
				output_file = strtok(&command[redirect_pos + 1], " \t\n");

				if (output_file == NULL || strtok(NULL, " \t\n") != NULL) {
					char error_message[30] = "Invalid redirection\n";
					write(STDERR_FILENO, error_message, strlen(error_message));
					continue;
				}
			}

			// Varataan komenoille ja argumenteille muistia syötteen pituuden perusteella
			// -> mahdollistaa, sen että argumenttien määrää voi olla käytänössä mitä tahansa
			char **arguments = malloc((strlen(command) + 1) * sizeof(char *));

			if (arguments == NULL) {
				char error_message[30] = "Memory allocation failed\n";
				write(STDERR_FILENO, error_message, strlen(error_message));
				continue;
			}

			// Pilkotaan komentoriville syötetyt argumentit osiin (ehtona tab, space ja rivinvaihto)
			// tämän jälkeen tallenetaan osat argumenteille luotuun taulukkoon
			int argument_count = 0;
			char *command_part = strtok(command, " \t\n");

			while (command_part != NULL) {
				arguments[argument_count] = command_part;
				argument_count++;
				command_part = strtok(NULL, " \t\n");
			}

			arguments[argument_count] = NULL;

			if (argument_count == 0) {
				if (output_file != NULL) {
					char error_message[30] = "You are missing a command\n";
					write(STDERR_FILENO, error_message, strlen(error_message));
				}

				free(arguments);
				continue;
			}

			if (strcmp(arguments[0], "exit") == 0) {
				if (argument_count == 1) {
					exit_requested = 1;
					free(arguments);
					break;
				}

				char error_message[30] = "Invalid exit arguments\n";
				write(STDERR_FILENO, error_message, strlen(error_message));

				free(arguments);
				continue;
			}

			if (strcmp(arguments[0], "cd") == 0) {
				if (argument_count != 2 || chdir(arguments[1]) == -1) {
					char error_message[30] = "Invalid cd command\n";
					write(STDERR_FILENO, error_message, strlen(error_message));
				}

				free(arguments);
				continue;
			}

			// Luodaan hakupoluista uusi taulukko joka ylikirjoittaa / korvaa myös vanhan hakupolkutaulukon
			if (strcmp(arguments[0], "path") == 0) {
				char **new_path = malloc(argument_count * sizeof(char *));

				if (new_path == NULL) {
					char error_message[30] = "Memory allocation failed\n";
					write(STDERR_FILENO, error_message, strlen(error_message));
					free(arguments);
					continue;
				}

				int i;

				for (i = 1; i < argument_count; i++) {
					new_path[i - 1] = malloc(strlen(arguments[i]) + 1);

					if (new_path[i - 1] == NULL) {
						break;
					}

					strcpy(new_path[i - 1], arguments[i]);
				}

				new_path[i - 1] = NULL;

				if (i == argument_count) {
					free_shell_path(shell_path);
					shell_path = new_path;

				} else {
					// Vapautetaan hakupolulle ja hakupolkutaulukolle varattu muisti
					free_shell_path(new_path);
					char error_message[30] = "Memory allocation failed\n";
					write(STDERR_FILENO, error_message, strlen(error_message));
				}

				free(arguments);
				continue;
			}

			// fork luo "lapsiprosessin"
			int fork_result = fork();

			if (fork_result < 0) {
				char error_message[30] = "Fork failed\n";
				write(STDERR_FILENO, error_message, strlen(error_message));

			} else if (fork_result == 0) {

				for (int i = 0; shell_path[i] != NULL; i++) {
					// Luodaan suoritettavan ohjelman ohjelmapolku
					char *program_path = malloc(strlen(shell_path[i]) + strlen(arguments[0]) + 2);

					if (program_path == NULL) {
						break;
					}

					sprintf(program_path, "%s/%s", shell_path[i], arguments[0]);

					// Tarkastetaan että luvat on kunnossa
					if (access(program_path, X_OK) == 0) {
						if (output_file != NULL) {
							// Luodaan tulostustiedosto ohjataan normaali + virhetuloste tähän samaan tiedostoon
							int output_fd = creat(output_file, 0644);

							if (output_fd == -1) {
								free(program_path);
								break;
							}

							if (dup2(output_fd, STDOUT_FILENO) == -1 ||
							    dup2(output_fd, STDERR_FILENO) == -1) {
								close(output_fd);
								free(program_path);
								break;
							}

							if (close(output_fd) == -1) {
								free(program_path);
								break;
							}
						}

						execv(program_path, arguments);
						free(program_path);
						break;
					}

					free(program_path);
				}

				char error_message[30] = "Executing command failed\n";
				write(STDERR_FILENO, error_message, strlen(error_message));

				free_shell_path(shell_path);
				free(arguments);
				free(line);
				_exit(1);

			} else {
				process_count++;
			}

			free(arguments);
		}

		// Pääprosessi odottaa kaikkien lapsiprosessien päättymistä ennen seuraavaa komentoriviä
		for (int i = 0; i < process_count; i++) {
			if (wait(NULL) == -1) {
				char error_message[30] = "Wait failed\n";
				write(STDERR_FILENO, error_message, strlen(error_message));
			}
		}

		if (exit_requested == 1) {
			if (input != stdin) {
				fclose(input);
			}

			free_shell_path(shell_path);
			free(line);
			exit(0);
		}
	}
}
