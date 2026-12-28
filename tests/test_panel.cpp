/* TikTron by DarthPoti - prueba de la ventana «Editar clip» sin OBS
 * Copyright (C) 2026 DarthPoti - SPDX-License-Identifier: GPL-3.0-or-later
 * Pulsa los botones de verdad y comprueba lo que recibe el plugin. */
#include "../src/guide-qt.h"
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <cstdio>
#include <cstring>

static QString accion, dato;

static int valor(const char *k, char *b, int cap, void *)
{
	const char *v = "";
	if (!strcmp(k, "clip:7:subs"))
		v = "0:00\tHOLA A TODOS\n0:03\tMENUDA JUGADA\n";
	else if (!strcmp(k, "clip:7:nombre"))
		v = "clip.mkv";
	else if (!strcmp(k, "clip:7:pos"))
		v = "abajo";
	snprintf(b, (size_t)cap, "%s", v);
	return (int)strlen(b);
}
static int filas(char *b, int cap, void *)
{
	return snprintf(b, (size_t)cap, "7\tListo\tclip.mkv\t100\t/x.mp4\t1\n");
}
static void hacer(const char *a, const char *d, void *)
{
	accion = QString::fromUtf8(a);
	dato = QString::fromUtf8(d);
}
static QPushButton *boton(const QString &t)
{
	for (QWidget *w : QApplication::allWidgets())
		if (auto *b = qobject_cast<QPushButton *>(w))
			if (b->text() == t && b->isVisible())
				return b;
	return nullptr;
}
#define OK(c) \
	if (!(c)) { \
		printf("FALLO linea %d: %s\n%s", __LINE__, #c, dato.toUtf8().constData()); \
		return 1; \
	}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	ct_panel_field ed[] = {{CT_F_TEXT, "texto", "Texto", nullptr, nullptr},
			       {CT_F_COMBO, "pos", "Donde", nullptr, "arriba|Arriba\nabajo|Abajo"}};
	ct_panel_desc d = {};
	d.btn_edit = "Editar";
	d.edit_save = "Convertir";
	d.edit_cancel = "Cerrar";
	d.edit_fields = ed;
	d.nedit = 2;
	d.get_value = valor;
	d.get_rows = filas;
	d.action = hacer;
	d.start_tab = 1;
	OK(ct_panel_qt_show(CT_GUIDE_ABI, nullptr, &d) == 1);
	OK(ct_panel_qt_show(CT_GUIDE_ABI - 1, nullptr, &d) == 0);
	QTest::qWait(900);
	OK(boton("Editar") && !boton("Editar")->isEnabled());
	for (QWidget *w : QApplication::allWidgets())
		if (auto *t = qobject_cast<QTableWidget *>(w))
			t->selectRow(0);
	OK(boton("Editar")->isEnabled());
	QTest::mouseClick(boton("Editar"), Qt::LeftButton);
	QTest::qWait(100);
	QWidget *v = boton("Convertir")->window();
	auto campos = v->findChildren<QLineEdit *>();
	OK(campos.size() == 3 && campos[1]->text() == "HOLA A TODOS");
	OK(v->findChild<QComboBox *>()->currentData().toString() == "abajo");
	QTest::keyClicks(campos[0], "Mi victoria");
	QTest::keyClick(campos[0], Qt::Key_Return);
	OK(accion.isEmpty()); /* Intro no convierte */
	v->findChild<QComboBox *>()->setCurrentIndex(0);
	campos[2]->setText(QString::fromUtf8("menuda\tpartida ñ"));
	QTest::mouseClick(boton("Convertir"), Qt::LeftButton);
	OK(accion == "editar");
	OK(dato == QString::fromUtf8("7\npos\tarriba\ntexto\tMi victoria\nsub\t1\tmenuda partida ñ\n"));
	QTest::qWait(100);
	OK(!boton("Convertir"));
	puts("test_panel: OK");
	return 0;
}
