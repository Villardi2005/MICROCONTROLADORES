

function obterDataLocal(data) {

    if (!data) {
        return "";
    }

    const dataLocal = new Date(data);

    const ano = dataLocal.getFullYear();

    const mes = String(dataLocal.getMonth() + 1)
        .padStart(2, "0");

    const dia = String(dataLocal.getDate())
        .padStart(2, "0");

    return ano + "-" + mes + "-" + dia;
}

function limparFiltrosTransacoes() {

    document.getElementById("filtro_terminal_transacao").value = "";
    document.getElementById("filtro_status").value = "";
    document.getElementById("filtro_data_transacao").value = "";

    carregarTransacoes();
}

function limparFiltrosAlertas() {

    document.getElementById("filtro_terminal_alerta").value = "";
    document.getElementById("filtro_tipo_alerta").value = "";
    document.getElementById("filtro_data_alerta").value = "";

    carregarAlertas();
}


function formatarValor(valor) {
    return Number(valor).toLocaleString("pt-BR", {
        style: "currency",
        currency: "BRL"
    });
}

async function carregarResumo() {
    const resposta = await fetch("/api/resumo");
    const dados = await resposta.json();

    document.getElementById("total_vendido").textContent =
        formatarValor(dados.total_vendido);

    document.getElementById("total_transacoes").textContent =
        dados.total_transacoes;

    document.getElementById("aprovadas").textContent =
        dados.transacoes_aprovadas || 0;

    document.getElementById("recusadas").textContent =
        dados.transacoes_recusadas || 0;
}


async function carregarTransacoes() {

    const resposta = await fetch("/api/transacoes");

    if (!resposta.ok) {
        throw new Error("Erro ao consultar transações");
    }

    const transacoes = await resposta.json();

    const tabela = document.getElementById("tabela_transacoes");

    tabela.innerHTML = "";

    const filtroTerminal = document.getElementById(
        "filtro_terminal_transacao").value.trim().toLowerCase();

    const filtroStatus = document.getElementById(
        "filtro_status").value;

    const filtroData = document.getElementById(
        "filtro_data_transacao").value;

    let totalAprovado = 0;
    let totalRecusado = 0;

    transacoes.forEach(function(transacao) {

        if (transacao.status === "aprovada") {
            totalAprovado += transacao.valor;
        } else if (transacao.status === "recusada") {
            totalRecusado += transacao.valor;
        }

        const terminal = String(transacao.id_terminal || "")
            .toLowerCase();

        if (filtroTerminal &&
            !terminal.includes(filtroTerminal)) {
            return;
        }

        if (filtroStatus &&
            transacao.status !== filtroStatus) {
            return;
        }

        if (filtroData &&
            obterDataLocal(transacao.data_hora) !== filtroData) {
            return;
        }

        const linha = document.createElement("tr");

        const valores = [
            transacao.id_transacao,
            transacao.id_terminal,
            formatarValor(transacao.valor),
            transacao.status,
            transacao.data_hora
                ? new Date(transacao.data_hora)
                    .toLocaleString("pt-BR")
                : "-"
        ];

        valores.forEach(function(valor) {

            const coluna = document.createElement("td");

            coluna.textContent = valor;

            linha.appendChild(coluna);
        });

        const colunaComprovante = document.createElement("td");

        if (transacao.status === "aprovada") {

            const botao = document.createElement("button");

            botao.textContent = "Visualizar";

            botao.onclick = function() {
                mostrarComprovante(transacao);
            };

            colunaComprovante.appendChild(botao);

        } else {

            colunaComprovante.textContent = "-";
        }

        linha.appendChild(colunaComprovante);

        tabela.appendChild(linha);
    });

    if (tabela.children.length === 0) {

        tabela.innerHTML =
            '<tr><td colspan="6">' +
            'Nenhuma transação encontrada.' +
            '</td></tr>';
    }

    criarGrafico(totalAprovado, totalRecusado);
}


function criarGrafico(aprovado, recusado) {
    const grafico = document.getElementById("grafico");
    grafico.innerHTML = "";

    const maior = Math.max(aprovado, recusado, 1);

    [aprovado, recusado].forEach(function(valor, indice) {
        const grupo = document.createElement("div");

        const barra = document.createElement("div");
        barra.className = "barra";
        barra.style.height = (valor / maior * 130) + "px";

        const legenda = document.createElement("p");
        legenda.textContent = indice === 0 ? "Aprovadas" : "Recusadas";

        grupo.appendChild(barra);
        grupo.appendChild(legenda);
        grafico.appendChild(grupo);
    });
}


async function carregarTerminais() {

    const area = document.getElementById("terminais");

    try {

        const resposta = await fetch("/api/terminais");

        if (!resposta.ok) {
            throw new Error("Erro na API");
        }

        const terminais = await resposta.json();

        area.innerHTML = "";

        if (terminais.length === 0) {
            area.textContent = "Nenhum terminal cadastrado.";
            return;
        }

        terminais.forEach(function(terminal) {

            const card = document.createElement("div");
            card.className = "terminal";

            const nome = document.createElement("h3");
            nome.textContent = terminal.nome;

            const id = document.createElement("p");
            id.textContent = "ID: " + terminal.id_terminal;

            const estado = document.createElement("p");

            if (terminal.ativo) {

                estado.textContent = "Estado: Ativa";
                estado.className = "ativo";

            } else {

                estado.textContent = "Estado: Bloqueada";
                estado.className = "bloqueado";
            }

            card.appendChild(nome);
            card.appendChild(id);
            card.appendChild(estado);

            if (!terminal.ativo) {

                const botao = document.createElement("button");

                botao.textContent = "Recuperar terminal";

                botao.onclick = function() {
                    abrirRecuperacao(terminal.id_terminal);
                };

                card.appendChild(botao);
            }

            area.appendChild(card);
        });

    } catch (erro) {

        area.textContent = "Erro ao consultar os terminais.";
    }
}


let terminalSelecionado = "";
let recuperando = false;

function abrirRecuperacao(idTerminal) {

    if (recuperando) {
        return;
    }

    terminalSelecionado = idTerminal;

    document.getElementById("terminal_recuperacao").textContent =
        "Terminal selecionado: " + idTerminal;

    document.getElementById("chave_admin").value = "";

    document.getElementById("mensagem_recuperacao").textContent = "";

    document.getElementById("recuperacao").hidden = false;

    document.getElementById("recuperacao").scrollIntoView({
        behavior: "smooth"
    });
}

function cancelarRecuperacao() {

    if (recuperando) {
        return;
    }

    terminalSelecionado = "";

    document.getElementById("chave_admin").value = "";

    document.getElementById("recuperacao").hidden = true;
}

async function confirmarRecuperacao() {

    const chave = document.getElementById("chave_admin").value;

    const mensagem = document.getElementById(
        "mensagem_recuperacao");

    const botao = document.getElementById("botao_confirmar");

    if (!terminalSelecionado || recuperando) {
        return;
    }

    if (chave === "") {

        mensagem.textContent = "Digite a chave do administrador.";
        mensagem.className = "bloqueado";

        return;
    }

    recuperando = true;
    botao.disabled = true;

    try {

        const resposta = await fetch(
            "/api/terminais/" +
            encodeURIComponent(terminalSelecionado) +
            "/ativar",
            {
                method: "PUT",
                headers: {
                    "X-Admin-Key": chave
                }
            }
        );

        const dados = await resposta.json();

        if (!resposta.ok) {

            mensagem.textContent =
                dados.erro || "Erro na recuperação.";

            mensagem.className = "bloqueado";

            return;
        }

        mensagem.textContent = dados.mensagem;
        mensagem.className = "ativo";

        terminalSelecionado = "";

        await carregarTerminais();
        await carregarAlertas();

    } catch (erro) {

        mensagem.textContent =
            "Erro de comunicação com o servidor.";

        mensagem.className = "bloqueado";

    } finally {

        document.getElementById("chave_admin").value = "";

        recuperando = false;
        botao.disabled = false;
    }
}



async function carregarAlertas() {

    const area = document.getElementById("alertas");

    try {

        const resposta = await fetch("/api/alertas");

        if (!resposta.ok) {
            throw new Error("Erro na API");
        }

        const alertas = await resposta.json();

        const filtroTerminal = document.getElementById(
            "filtro_terminal_alerta").value.trim().toLowerCase();

        const filtroTipo = document.getElementById(
            "filtro_tipo_alerta").value;

        const filtroData = document.getElementById(
            "filtro_data_alerta").value;

        area.innerHTML = "";

        alertas.forEach(function(alerta) {

            const terminal = String(alerta.id_terminal)
                .toLowerCase();

            if (filtroTerminal &&
                !terminal.includes(filtroTerminal)) {
                return;
            }

            if (filtroTipo === "terminal_recuperado" &&
                alerta.tipo !== "terminal_recuperado") {
                return;
            }

            if (filtroTipo === "violacao" &&
                alerta.tipo === "terminal_recuperado") {
                return;
            }

            if (filtroData &&
                obterDataLocal(alerta.data_hora) !== filtroData) {
                return;
            }

            const linha = document.createElement("tr");

            let tipo = alerta.tipo;

            if (tipo === "terminal_recuperado") {

                tipo = "Terminal recuperado";
                linha.className = "linha_recuperada";

            } else {

                linha.className = "linha_alerta";
            }

            const valores = [
                alerta.id,
                alerta.id_terminal,
                tipo,
                alerta.data_hora
                    ? new Date(alerta.data_hora)
                        .toLocaleString("pt-BR")
                    : "-"
            ];

            valores.forEach(function(valor) {

                const coluna = document.createElement("td");

                coluna.textContent = valor;

                linha.appendChild(coluna);
            });

            area.appendChild(linha);
        });

        if (area.children.length === 0) {

            area.innerHTML =
                '<tr><td colspan="4">' +
                'Nenhuma ocorrência encontrada.' +
                '</td></tr>';
        }

    } catch (erro) {

        area.innerHTML =
            '<tr><td colspan="4">' +
            'Erro ao consultar o histórico.' +
            '</td></tr>';
    }
}


function mostrarComprovante(transacao) {
    const comprovante = document.getElementById("comprovante");
    const dados = document.getElementById("dados_comprovante");

    dados.textContent =
        "MAQUININHA SEGURA\n" +
        "SEM VALOR FISCAL\n\n" +
        "Transação: " + transacao.id_transacao + "\n" +
        "Terminal: " + transacao.id_terminal + "\n" +
        "Valor: " + formatarValor(transacao.valor) + "\n" +
        "Data: " + new Date(transacao.data_hora)
            .toLocaleString("pt-BR") + "\n" +
        "Status: APROVADA";

    comprovante.hidden = false;

    comprovante.scrollIntoView({
        behavior: "smooth"
    });
}

function fecharComprovante() {
    document.getElementById("comprovante").hidden = true;
}

async function atualizarDashboard() {
    try {
        await carregarResumo();
        await carregarTransacoes();

        document.getElementById("ultima_atualizacao").textContent =
            "Última atualização das vendas: " +
            new Date().toLocaleTimeString("pt-BR");

    } catch (erro) {
        console.error("Erro ao carregar dashboard:", erro);

        document.getElementById("ultima_atualizacao").textContent =
            "Erro ao atualizar as vendas.";
    }

    await carregarTerminais();
    await carregarAlertas();
}

atualizarDashboard();
setInterval(atualizarDashboard, 5000);
