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

 

 

 

 
