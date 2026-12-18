<!-- direct.xsl — ПРЯМАЯ трансформация ленты (ноль слоёв интерпретации).
     Задача: n символов P на ленте -> 2n Q; финальная конфигурация TM
     (проверено байт-в-байт против остатка SCP4 r_TMDoublePQ_2).
     XSLT 1.0, без расширений — работает и на libxslt, и на Saxon.
     © Корлюков Павел Николаевич (Pavel Karliukou), 2026. -->
<xsl:stylesheet xmlns:xsl="http://www.w3.org/1999/XSL/Transform" version="1.0">
  <xsl:output method="xml" omit-xml-declaration="yes"/>

  <!-- n = число P на ленте -->
  <xsl:variable name="n" select="count(//Cell[text()='P']) + count(//Symbol[text()='P'])"/>

  <xsl:template match="/*">
    <xsl:variable name="total" select="2 * $n"/>
    <tm>
      <LeftTape>
        <Nod><Cell>B</Cell>
          <xsl:call-template name="run">
            <xsl:with-param name="count" select="$total"/>
            <xsl:with-param name="char" select="'Q'"/>
          </xsl:call-template>
        </Nod>
      </LeftTape>
      <Symbol>B</Symbol>
      <RightTape>
        <Nod><Cell>B</Cell>
          <xsl:call-template name="run">
            <xsl:with-param name="count" select="2"/>
            <xsl:with-param name="char" select="'B'"/>
          </xsl:call-template>
        </Nod>
      </RightTape>
    </tm>
  </xsl:template>

  <!-- строит хвост цепочки Nod: count ячеек char + хвост 6 B (для LeftTape) -->
  <xsl:template name="run">
    <xsl:param name="count"/>
    <xsl:param name="char"/>
    <xsl:choose>
      <xsl:when test="$count &gt; 0">
        <Nod><Cell><xsl:value-of select="$char"/></Cell>
          <xsl:call-template name="run">
            <xsl:with-param name="count" select="$count - 1"/>
            <xsl:with-param name="char" select="$char"/>
          </xsl:call-template>
        </Nod>
      </xsl:when>
      <xsl:when test="$char = 'Q'">
        <!-- хвост: 6 B -->
        <xsl:call-template name="run">
          <xsl:with-param name="count" select="6"/>
          <xsl:with-param name="char" select="'B'"/>
        </xsl:call-template>
      </xsl:when>
    </xsl:choose>
  </xsl:template>
</xsl:stylesheet>
