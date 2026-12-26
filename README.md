---

## 4. `docs/REDTEAM.md` (documentação red team)

````markdown
# my_shell — Guia Red Team

Este shell foi projetado para ser útil em **engajamentos red team**:
reconhecimento rápido, execução de comandos sem dependências, controle
de rastros. **Use apenas em sistemas autorizados.**

## Por que usar em red team

1. **Binário estático único**: copie `bin/my_shell` para o alvo e rode.
   Sem `apt`, sem `ldd`, sem `libreadline.so`. Funciona em qualquer
   Linux x86_64 (Ubuntu, Debian, Alpine com glibc compatível, CentOS).

2. **Zero rastro de instalação**: não escreve em `/usr`, não modifica
   `~/.bashrc`, não registra em `apt`. O histórico é opcional.

3. **Recon em um comando**: `recon` faz o básico (user, kernel, os,
   net, ports, suid, history) sem precisar encadear 7 comandos.

4. **Controle de histórico**: `hist disable` desliga persistência;
   `hist clear` apaga; `shred` sobrescreve arquivos.

## Fluxo típico de engajamento

### 1. Transferir e executar (sem instalar)

```bash
# Na sua máquina
scp bin/my_shell user@target:/tmp/.sh

# No alvo
chmod +x /tmp/.sh
/tmp/.sh
```
````
