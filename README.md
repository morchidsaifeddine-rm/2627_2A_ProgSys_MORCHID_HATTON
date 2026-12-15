Compte rendu programmation systeme 08/12/2026 

Question 1) le but est d'afficher le message à partir du prompt enseah% 

On n'utilise pas printf donc on écrit write(fd, buffer, nombre_d_octets) et on récupère la longueur de la chaîne de caractère grâce à strnlen  

Question 2) a) 

Read nous renvoie : n octets lus, 0 en fin de fichier ce qui correspond à un contrôle , -1 en cas d'erreur  

mettre '\0' à la position n, pour terminer la chaîne 

Si on appuie seulement sur Entrée, la ligne est vide après nettoyage. Il faut donc réafficher le prompt, sans lancer de fork. 

Question 2)b)  

Fork permet de dupliquer le processus mais sont indépendant c'est à dire ils ont chacun leur variables et leur emplacement mémoire   

Pour réussir à savoir lequel est lequel on se sert de la valeur PID qui est d'ailleurs unique , s'il vaut 0, il s'agit du "fils", s'il vaut plus que 0, il s'agit du père (donc le shell), s'il vaut –1, il y a une erreur et le fils n'a pas été crée. 

Fork donne une copie du shell mais c'est exec qui permet l'action de la commande le PID reste le même  

La ligne qui suit ne s'execute que si exec échoue  

Waitpid dit au père d'attendre que le fils ait finit en renseignant le pid du fils  


question 3)
exit : c'est une commande interne du shell, pas un programme externe.
  On la compare à la ligne saisie avant tout `fork` : si elle correspond,
  on sort de la boucle principale sans créer de processus fils.
ctrl+d : ce n'est pas un caractère reçu, mais une fin d'entrée (EOF).
  L'appel système `read` renvoie alors `0`. `read_command` renvoie dans ce cas
  `READ_EOF` quand aucun caractère n'a été saisi sur la ligne.
- Les deux cas aboutissent au même endroit, après la boucle : le message
  `Bye bye...` n'est écrit qu'une seule fois.


Détection de la fin d'entrée dans le  `read_command` :
```c
if (count == 0) {
    if (length == 0 && !overflow)
        return READ_EOF;
    break;
}
```

Traitement dans `shell_loop` :
```c
if (result == READ_EOF) {
    if (write_text(STDOUT_FILENO, "\n") == -1)
        return -1;
    break;
}

if (strncmp(command, "exit", sizeof("exit")) == 0)
    break;
...
return write_text(STDOUT_FILENO, BYE_MESSAGE);
```
`sizeof("exit")` vaut 5 (4 lettres + `\0`), ce qui impose une égalité exacte :
`exitabc` n'est donc pas pris pour `exit`.




Question 4) 

waitpid(pid, &status, 0) remplit un entier status avec la façon dont le fils a fini. Avant, on passait NULL.
On lit ce status avec des macros :
WIFEXITED puis WEXITSTATUS : fin normale;
WIFSIGNALED puis WTERMSIG : fin par signal et son numéro.
On garde ce résultat dans une structure CommandResult.
write_number convertit le nombre en texte à la main.

127 : commande introuvable 
126 : commande trouvée mais impossible à lancer.
on avait déterminé ces valeurs dans le début de notre coe.


Question 5) 

On prend l'heure deux fois une fois quand la commande se lance et une fois quand elle a finit et on fait donc arrivéé - départ 
c'est a dire avant le fork et après le waitpid



Mesure dans `execute_command` :
```c
clock_gettime(CLOCK_MONOTONIC, &start);

pid_t pid = fork();
...
wait_for_child(pid, &last->status);

clock_gettime(CLOCK_MONOTONIC, &end);
last->elapsed_ms = elapsed_ms(start, end);
```

Conversion en millisecondes :
```c
long long seconds     = end.tv_sec  - start.tv_sec;
long long nanoseconds = end.tv_nsec - start.tv_nsec;

return (seconds * NS_PER_SECOND + nanoseconds) / NS_PER_MS;
```


Affichage dans `display_prompt` :
```c
write_text(STDOUT_FILENO, "|");
write_number(last->elapsed_ms);
write_text(STDOUT_FILENO, "ms] % ");
```

### Test
```
$ ./enseash
Bienvenue dans le Shell ENSEA.
Pour quitter, tapez 'exit'.
enseash % true
enseash [exit:0|2ms] % false
enseash [exit:1|3ms] % abcdef
Error: command execution failed.
enseash [exit:1|0ms] % exit
Bye bye...
$
```

### Remarques
- La durée mesurée inclut aussi le `fork` et le lancement du programme, pas
  seulement son exécution.
- Les chiffres exacts varient d'une exécution à l'autre.
- Une commande introuvable renvoie le code 1 et affiche une durée proche de
  0 ms, car l'échec du `exec` est quasi immédiat.

## Question 6 : Exécution de commandes avec arguments

### Objectif
Permettre de lancer des commandes qui prennent des arguments, comme
`hostname -i` ou `ls -l`, et plus seulement des commandes simples :

```
enseash % hostname -i
10.10.2.245
enseash [exit:0|3ms] % ls -l
...
```

### Principe
- Jusqu'à la question 5, la ligne saisie était passée telle quelle à `execlp`,
  donc `ls -l` était cherché comme un programme nommé « ls -l ». Il faut
  maintenant **découper la ligne en mots**.
- La fonction `parse_command` parcourt la ligne : elle saute les espaces,
  repère le début de chaque mot, puis remplace l'espace qui suit par un `\0`
  pour terminer ce mot. Les pointeurs vers les mots sont rangés dans un tableau
  `arguments[]`. La ligne est découpée sur place, sans copie.
- Le tableau se termine par `NULL` : c'est ce qui indique à `exec` où s'arrête
  la liste d'arguments. Pour `ls -l /tmp`, on obtient
  `{"ls", "-l", "/tmp", NULL}`.
- `execlp` est remplacé par `execvp(arguments[0], arguments)`, qui prend un
  tableau d'arguments déjà construit et cherche le programme dans le `PATH`.
- Plusieurs espaces consécutifs sont acceptés, et le nombre d'arguments est
  limité par la constante `MAX_ARGUMENTS` (128) : au-delà, une erreur est
  affichée.
- La commande `exit` est maintenant testée **après** le découpage, sur
  `arguments[0]` avec un seul mot. `exit` quitte donc le shell, alors que
  `exit foo` est traité comme une commande normale.

### Extraits de code

Découpage de la ligne :
```c
while (*line != '\0') {
    while (isspace((unsigned char)*line))
        line++;

    if (*line == '\0')
        break;

    arguments[count++] = line;      /* début d'un mot */

    while (*line != '\0' && !isspace((unsigned char)*line))
        line++;

    if (*line != '\0')
        *line++ = '\0';             /* fin du mot */
}
arguments[count] = NULL;
```

Exécution dans le fils :
```c
execvp(arguments[0], arguments);
```

### Test
```
$ ./enseash
Bienvenue dans le Shell ENSEA.
Pour quitter, tapez 'exit'.
enseash % ls -l /tmp
...
enseash [exit:0|2ms] % echo   bonjour   le monde
bonjour le monde
enseash [exit:0|2ms] % sleep 2
enseash [exit:0|2001ms] % abcdef x
Error: command execution failed.
enseash [exit:1|0ms] % exit
Bye bye...
$
```

### Remarques
- Avec `sleep 2`, la durée affichée est proche de 2000 ms, ce qui confirme que
  la mesure de la question 5 fonctionne avec des commandes longues.
- Une ligne vide ou ne contenant que des espaces ne lance aucun processus.
- Une commande introuvable est signalée sur `stderr`, et le prompt suivant
  affiche le code 1.
