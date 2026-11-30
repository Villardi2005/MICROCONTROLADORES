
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
    const transacoes = await resposta.json();

    const tabela = document.getElementById("tabela_transacoes");
    tabela.innerHTML = "";

    let totalAprovado = 0;
    let totalRecusado = 0;

    transacoes.forEach(function(transacao) {
        const linha = document.createElement("tr");

        const valores = [
            transacao.id_transacao,
            transacao.id_terminal,
            formatarValor(transacao.valor),
            transacao.status,
            transacao.data_hora
                ? new Date(transacao.data_hora).toLocaleString("pt-BR")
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

        if (transacao.status === "aprovada") {
            totalAprovado += transacao.valor;
        } else if (transacao.status === "recusada") {
            totalRecusado += transacao.valor;
        }
    });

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

            area.appendChild(card);
        });

    } catch (erro) {
        area.textContent = "Erro ao consultar os terminais.";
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

        area.innerHTML = "";

        if (alertas.length === 0) {
            area.textContent = "Nenhum alerta de segurança registrado.";
            return;
        }

        alertas.reverse();

        alertas.forEach(function(alerta) {
            const card = document.createElement("div");
            card.className = "alerta";

            const tipo = document.createElement("h3");
            tipo.textContent = alerta.tipo;

            const terminal = document.createElement("p");
            terminal.textContent = "Terminal: " + alerta.id_terminal;

            const data = document.createElement("p");
            data.textContent = "Data: " +
                new Date(alerta.data_hora).toLocaleString("pt-BR");

            card.appendChild(tipo);
            card.appendChild(terminal);
            card.appendChild(data);

            area.appendChild(card);
        });

    } catch (erro) {
        area.textContent = "Erro ao consultar os alertas.";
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

atualizarDashboard();
setInterval(atualizarDashboard, 5000);