
# Maquininha Segura — Projeto de Microcontroladores

## 1. Sobre o projeto

Projeto desenvolvido para a disciplina de Microcontroladores da PUC-Rio, com base em um desafio proposto em parceria com a Stone.

O objetivo é simular uma maquininha de pagamentos com validação de transações e mecanismos de segurança para detectar violações e impedir o uso de terminais comprometidos.

O projeto é dividido em firmware para Arduino, backend em Python, banco de dados SQLite e dashboard.

Este README documenta principalmente o backend, os testes realizados e a integração simulada com o módulo de segurança.

## 2. Tecnologias utilizadas

- **Python:** implementação do backend e da central de segurança.
- **Flask:** criação da API de pagamentos, terminais e alertas.
- **SQLite:** armazenamento de cartões, terminais, transações e alertas.
- **Werkzeug:** verificação dos PINs por meio de hashes.
- **Cryptography:** autenticação e descriptografia de mensagens AES-GCM.
- **Requests:** comunicação HTTP na simulação de pagamentos.
- **PySerial:** comunicação serial com o Arduino.
- **Arduino/C++:** firmware do módulo de segurança.
- **GitHub:** versionamento e compartilhamento do código.

## 3. Estrutura do projeto

```text
MICROCONTROLADORES/
├── backend/
│   ├── app.py
│   ├── banco.py
│   ├── cadastrar_cartoes.py
│   ├── central.py
│   ├── principal.cpp
│   ├── serial_bridge.py
│   └── requirements.txt
├── dashboard/
│   ├── index.html
│   ├── script.js
│   └── style.css
├── docs/
│   └── diagrama_uml.md
└── README.md
```

O banco de dados `maquininha.db` é criado localmente e não é enviado ao GitHub. O arquivo `estado.db`, utilizado pela central de segurança na comunicação serial, também é local.

## 4. Funcionalidades implementadas

### Pagamentos e cartões fictícios

O backend permite realizar pagamentos simulados utilizando cartão, PIN e valor da compra.

O sistema verifica:

1. Se o terminal está cadastrado e ativo.
2. Se o cartão existe e está ativo.
3. Se o PIN informado está correto.
4. Se existe saldo suficiente.

Quando todas as verificações são aprovadas, o valor é descontado do saldo e a transação é registrada.

Caso contrário, a compra é recusada e o motivo é armazenado no banco.

### Histórico e resumo

O sistema permite consultar as transações realizadas, incluindo pagamentos aprovados e recusados.

Também disponibiliza um resumo das operações e arquivos de dashboard para visualização das informações.

### Meta 2 — Gerenciamento de terminais

Foram implementadas funcionalidades para cadastrar, listar, bloquear e ativar terminais.

Cada terminal possui:

- Identificador.
- Nome.
- Estado de funcionamento (ativo ou bloqueado).

Terminais bloqueados não podem realizar pagamentos.

### Meta 2 — Registro de alertas

Foi implementado um sistema para receber e armazenar alertas de segurança.

Cada alerta registra:

- Identificador do terminal.
- Tipo de violação.
- Data e horário do evento.

Os alertas podem ser consultados por meio da API.

O recebimento de alertas comuns pela API é separado da autenticação criptográfica realizada pela central de segurança.

### Meta 2 — Bloqueio automático por violação

O backend foi integrado ao módulo de segurança desenvolvido pelo grupo.

Quando a central identifica uma mensagem autenticada de violação, o sistema registra o alerta e bloqueia automaticamente o terminal correspondente.

Os demais terminais continuam funcionando normalmente.

### Meta 2 — Integração com módulo de segurança

O arquivo `central.py` realiza a verificação das mensagens criptografadas.

A central utiliza AES-GCM para autenticar as mensagens e possui mecanismos para rejeitar mensagens adulteradas ou repetidas.

A integração foi testada em simulação, sem necessidade de Arduino físico.

## 5. Como executar o backend

### Acessar a pasta

```bash
cd backend
```

### Criar e ativar o ambiente virtual

```bash
python -m venv .venv
source .venv/bin/activate
```

### Instalar as dependências

```bash
python -m pip install -r requirements.txt
```

### Preparar o banco de dados

```bash
python banco.py
```

### Cadastrar cartões de teste

```bash
python cadastrar_cartoes.py
```

Os cartões utilizados são fictícios e servem apenas para demonstração.

### Iniciar o servidor

```bash
python app.py
```

O servidor estará disponível em:

`http://127.0.0.1:5000`

### Cadastrar um terminal

Com o Flask funcionando, execute:

```bash
curl -X POST http://127.0.0.1:5000/api/terminais \
-H "Content-Type: application/json" \
-d '{"id_terminal":"TERMINAL001","nome":"Maquininha Principal"}'
```

## 6. Endpoints da API

| Método | Endpoint | Funcionalidade |
|---|---|---|
| GET | `/` | Verificar o funcionamento do servidor |
| POST | `/api/transacoes` | Processar pagamentos |
| GET | `/api/transacoes` | Consultar histórico |
| GET | `/api/resumo` | Consultar resumo |
| POST | `/api/terminais` | Cadastrar terminal |
| GET | `/api/terminais` | Listar terminais |
| PUT | `/api/terminais/<id_terminal>/bloquear` | Bloquear terminal |
| PUT | `/api/terminais/<id_terminal>/ativar` | Ativar terminal |
| POST | `/api/alertas` | Registrar alerta |
| GET | `/api/alertas` | Consultar alertas |
| GET | `/dashboard` | Abrir dashboard |

### Exemplo de pagamento

```bash
curl -X POST http://127.0.0.1:5000/api/transacoes \
-H "Content-Type: application/json" \
-d '{"id_terminal":"TERMINAL001","id_cartao":"123456","pin":"1234","valor":5.00}'
```

A resposta informa o status, o identificador da transação, o terminal, o cartão e o valor.

Em caso de recusa, o motivo aparece no campo `motivo_recusa`.

### Consultar terminais

```bash
curl http://127.0.0.1:5000/api/terminais
```

### Consultar alertas

```bash
curl http://127.0.0.1:5000/api/alertas
```

### Bloquear um terminal manualmente

```bash
curl -X PUT http://127.0.0.1:5000/api/terminais/TERMINAL001/bloquear
```

### Ativar um terminal

```bash
curl -X PUT http://127.0.0.1:5000/api/terminais/TERMINAL001/ativar
```

## 7. Simulação da comunicação de pagamentos

Foi desenvolvido o arquivo `serial_bridge.py`, responsável por simular mensagens de pagamento e encaminhá-las à API Flask.

Com o servidor funcionando, execute em outro terminal:

```bash
python serial_bridge.py --simular
```

O programa permite testar a comunicação entre Python e Flask sem utilizar o Arduino físico.

Essa simulação de pagamentos é diferente da verificação criptográfica realizada pelo `central.py`.

## 8. Central de segurança

O arquivo `central.py` é responsável por verificar as mensagens protegidas pelo módulo de segurança.

A central realiza:

- Autenticação de mensagens com AES-GCM.
- Verificação de mensagens adulteradas.
- Proteção contra reenvio de mensagens.
- Identificação de avisos autenticados de violação.
- Registro de alertas no banco de dados.
- Bloqueio automático do terminal violado.

### Teste sem Arduino

Com o ambiente virtual ativado e dentro da pasta `backend`, execute:

```bash
python central.py TERMINAL001
```

O programa realiza uma demonstração com mensagens válidas, adulteradas, repetidas e um aviso autenticado de violação.

O terminal informado será bloqueado no banco de dados local durante o teste.

Para testar outro terminal cadastrado, basta alterar seu identificador.

### Comunicação com Arduino

O programa também possui uma opção para comunicação serial:

```bash
python central.py /dev/ttyACM0 TERMINAL001
```

A porta `/dev/ttyACM0` é apenas um exemplo.

A comunicação com o Arduino físico ainda precisa ser validada pelo grupo.

## 9. Testes realizados

Durante o desenvolvimento do backend, foram realizados testes de:

- Pagamento aprovado.
- Pagamento recusado por saldo insuficiente.
- PIN incorreto.
- Cartão inexistente.
- Terminal autorizado.
- Terminal desconhecido.
- Terminal bloqueado.
- Consulta ao histórico de transações.
- Consulta ao resumo das operações.
- Comunicação simulada com Flask.

### Testes da Meta 2

Foram realizados testes de:

- Cadastro e listagem de terminais.
- Ativação e bloqueio de terminais.
- Recebimento e registro de alertas.
- Consulta ao histórico de alertas.
- Rejeição de mensagens adulteradas.
- Rejeição de mensagens repetidas.
- Bloqueio automático após violação autenticada.
- Funcionamento independente dos terminais no backend.

### Teste de bloqueio automático

Inicialmente, os terminais `TERMINAL001` e `TERMINAL002` foram ativados.

Em seguida, foi executado:

```bash
python central.py TERMINAL001
```

A central simulou uma violação autenticada e bloqueou automaticamente o `TERMINAL001`.

Após a execução, foi confirmado que:

- `TERMINAL001` estava bloqueado.
- `TERMINAL002` continuava ativo.

### Teste de transações após violação

Foi realizada uma tentativa de pagamento de R$ 5,00 no `TERMINAL001`.

Resultado:

```json
{
  "id_transacao": "TX0017",
  "id_terminal": "TERMINAL001",
  "status": "recusada",
  "motivo_recusa": "terminal_bloqueado",
  "valor": 5.0
}
```

Em seguida, foi realizado um pagamento de R$ 5,00 no `TERMINAL002`.

Resultado:

```json
{
  "id_transacao": "TX0018",
  "id_terminal": "TERMINAL002",
  "status": "aprovada",
  "motivo_recusa": null,
  "saldo_restante": 30.0,
  "valor": 5.0
}
```

Os testes confirmaram que uma violação bloqueia o terminal afetado, mas não impede os demais terminais de realizar pagamentos.

Esses resultados foram obtidos em ambiente simulado, sem dois dispositivos físicos conectados simultaneamente.

## 10. Limitações e próximas etapas

A integração entre a central de segurança e o backend foi implementada e testada em simulação.

Ainda existem algumas etapas pendentes:

- Validar a comunicação com o Arduino físico.
- Integrar e testar o sensor de violação.
- Adaptar o controle de estado da central para múltiplos dispositivos simultâneos.
- Garantir a associação confiável entre cada Arduino e seu identificador.
- Implementar e validar o gerenciamento e a renovação das chaves de segurança.
- Validar a reativação segura após uma violação.
- Reforçar o controle de acesso às rotas administrativas e de alertas.

A chave criptográfica utilizada atualmente é de demonstração.

O projeto utiliza cartões e pagamentos fictícios e não deve ser utilizado para processar pagamentos reais.

## 11. Diagrama UML

A documentação UML do projeto está disponível em:

`docs/diagrama_uml.md`

Ela representa os fluxos de comunicação previstos entre os componentes do sistema.

As etapas de integração física ainda dependem de validação com o hardware.

## 12. Situação atual

O backend possui as principais funcionalidades de pagamento implementadas e testadas.

A API permite gerenciar cartões, terminais, transações e alertas de segurança.

A Meta 2 incluiu o gerenciamento de terminais, o registro de violações e o bloqueio automático após mensagens autenticadas pela central.

Os principais testes de software foram realizados com sucesso.

As próximas etapas envolvem a validação com o Arduino físico, os ajustes para múltiplos dispositivos simultâneos e os testes finais de integração do grupo.
