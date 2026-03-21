````
```sql
-- auto-generated definition
create table trade_sd_month_clear_seller_info
(
    id               bigint auto_increment comment '主键Id'
        primary key,
    settlement_month varchar(7)                          not null comment '结算月份(格式:YYYY-MM)',
    plant_id         int                                 not null comment '市场主体ID',
    item_type        int                                 not null comment '数据项类型(合并2025和2026版):
    1:总结算, 
    2:省内中长期合约, 
    3:银东双边交易, 
    4:银东竞价交易, 
    5:实时市场结算, 
    6:日前市场结算,
    
    
    11:政府授权, 
    12:日前偏差结算(2025), 
    13:实时偏差结算(2025), 
    14:启动分摊, 
    15:特殊机组补偿, 
    16:调频机会成本分摊, 
    17:市场超额收益返还, 
    18:日前偏差收益回收, 
    19:日前偏差收益返还, 
    20:用户侧中长期偏差收益回收,
    21:发电侧中长期偏差收益返还,
    22:集中调用时段价差,
    23:容量补偿费用,
    
    【2026版特有】: 
    51:运行成本补偿费用, 
    52:运行成本补偿费用分摊, 
    53:市场超额收益回收返还, 
    54:用户侧中长期偏差收益回收(2026),
    55:调频辅助服务费用分摊,
    
    【调整类】:
    61:月末退补调整,
    62:跨月退补调整,
    63:跨月偏差退补,
    64:退补联动费用,
    65:清算费用,
    
    【零售类】:
    71:现货零售费用,
    72:零售套餐结算费用,
    73:封顶结算差额费用,
    74:零售费用,
    75:售电公司应得费用',
    value_kind       int                                 not null comment '数值类别: 1:电量(VOL), 2:价格(PRICE), 3:电费(FEE), 4:统一结算价格(UNIFIED_PRICE)',
    d1               double                              null comment '第1天数据',
    d2               double                              null comment '第2天数据',
    d3               double                              null comment '第3天数据',
    d4               double                              null comment '第4天数据',
    d5               double                              null comment '第5天数据',
    d6               double                              null comment '第6天数据',
    d7               double                              null comment '第7天数据',
    d8               double                              null comment '第8天数据',
    d9               double                              null comment '第9天数据',
    d10              double                              null comment '第10天数据',
    d11              double                              null comment '第11天数据',
    d12              double                              null comment '第12天数据',
    d13              double                              null comment '第13天数据',
    d14              double                              null comment '第14天数据',
    d15              double                              null comment '第15天数据',
    d16              double                              null comment '第16天数据',
    d17              double                              null comment '第17天数据',
    d18              double                              null comment '第18天数据',
    d19              double                              null comment '第19天数据',
    d20              double                              null comment '第20天数据',
    d21              double                              null comment '第21天数据',
    d22              double                              null comment '第22天数据',
    d23              double                              null comment '第23天数据',
    d24              double                              null comment '第24天数据',
    d25              double                              null comment '第25天数据',
    d26              double                              null comment '第26天数据',
    d27              double                              null comment '第27天数据',
    d28              double                              null comment '第28天数据',
    d29              double                              null comment '第29天数据(非闰年2月为NULL)',
    d30              double                              null comment '第30天数据(2月为NULL)',
    d31              double                              null comment '第31天数据(小月为NULL)',
    monthly_total    double                              null comment '月度汇总值(电量/电费总和或均价)',
    create_time      timestamp default CURRENT_TIMESTAMP not null comment '入库时间',
    update_time      timestamp default CURRENT_TIMESTAMP not null on update CURRENT_TIMESTAMP comment '更新时间',
    constraint uk_settlement_data
        unique (settlement_month, plant_id, item_type, value_kind)
)
    comment '月清算单明细全兼容平铺表(31天自适应)' charset = utf8mb4;

create index idx_plant_id
    on trade_sd_month_clear_seller_info (plant_id);

create index idx_settlement_month
    on trade_sd_month_clear_seller_info (settlement_month);
```
````





```
- 26年:
    1. 省内实时市场结算:

    - 实时用电量、实时市场电价、实时电能量电费
    - 取值: item_type = 5 ;value_kind对应分别为: 1、2、3

    2. 省内日前市场结算:

    - 日前出清电量、日前市场出清电价、日前电能量电费
    - 取值: item_type = 6 ;value_kind对应分别为1、2、3

    3. 省内中长期结算:

    - 中长期合约电量、中长期合约电价、中长期合约电费
    - 取值: item_type = 2 ;value_kind对应分别为1、2、3

    4. 跨省跨区直接交易结算:

    - 银东双边电量、银东双边价格、银东双边电费、银东竞价电量、银东竞价价格、银东竞价电费
    - 取值: item_type = 3 代表银东双边item_type = 4代表银东竞价; value_kind对应分别为1、2、3

    5. 月末调整

    - 月末调整电量、月末调整均价、月末调整均价
    - 取值: item_type = 61 value_kind对应分别为1、2、3

    6. 运行成本类费用

    - 运行成本补偿费用、运行成本补偿费用分摊
    - 取值: item_type = 51、52 ;value_kind = 3

    7. 市场偏差类费用

    - 市场超额收益回收返还、用户侧中长期偏差收益回收
    - 取值: item_type = 53、54 value_kind = 3

    8. 辅助服务费用

    - 调频辅助服务费用分摊
    - 取值: item_type = 55 value_kind = 3

    9. 跨月调整

    - 跨月追退补结算电量、跨月追退补结算电费、清算费用
    - 取值: item_type = 62 value_kind对应分别为1、3; item_type = 65 value_kind = 3

    10. 总计

    - 总结算电量、总结算均价、总结算费用
    - 取值: item_type = 1 value_kind对应分别为1、2、3

    11. 零售费用

    - 零售套餐结算费用、封顶结算差额费用、零售费用
    - 取值: item_type = 72、73、74 value_kind = 3

    12. 应得费用

    - 应得费用
    - 取值: item_type = 75 value_kind = 3

- 25年
    1. 政府授权

    - 政府授权电量、政府授权价格、政府授权电费
    - 取值: item_type = 11 value_kind对应分别为1、2、3

    2. 银东双边

    - 银东双边电量、银东双边价格、银东双边电费
    - 取值: item_type = 3 value_kind对应分别为1、2、3

    3. 银东竞价

    - 银东竞价电量、银东竞价价格、银东竞价电费
    - 取值: item_type = 4 value_kind对应分别为1、2、3

    4. 省内中长期

    - 中长期合约电量、中长期合约加权价格、中长期合约加权价格
    - 取值: item_type = 2 value_kind对应分别为1、2、3

    5. 日前交易

    - 日前出清电量、日前偏差结算电量、日前统一结算价格、日前偏差电费
    - 取值: item_type = 6 value_kind = 1;item_type = 12 value_kind = 1;item_type = 6 value_kind = 4;item_type = 12
      value_kind = 3

    6. 实时交易

    - 实时用电量、实时偏差结算电量、实时统一结算价格、实时偏差电费
    - 取值: item_type = 5 value_kind = 1;item_type = 13 value_kind = 1;item_type = 5 value_kind = 4;item_type = 13
      value_kind = 3

    7. 其他系统运行费用

    - 调频机会成本分摊
    - 取值: item_type = 16 value_kind = 3

    8. 市场运行费用

    - 启动分摊、特殊机组补偿分摊、市场超额收益返还、日前偏差收益回收、日前偏差收益返还、用户侧中长期偏差收益回收、发电侧中长期偏差收益返还
    - 取值: item_type = 14、15、17、18、19、20、21 value_kind = 3

    9. 月末退补

    - 月末退补电量、月末退补电价、月末退补电费
    - 取值: item_type = 61 value_kind对应分别为1、2、3

    10. 跨月退补费用

    - 跨月退补电量、跨月退补电价、跨月退补电费、跨月偏差退补费用、退补联动费用
    - 取值: item_type = 62 value_kind对应分别为1、2、3 以及 item_type = 63、64 value_kind = 3

    11. 容量补偿费用

    - 容量补偿费用
    - 取值: item_type = 23 value_kind = 3

    12. 独立储能集中调用时段价差费用

    - 独立储能集中调用时段价差费用
    - 取值: item_type = 22 value_kind = 3

    13. 清算费用
        - 清算费用
        - 取值: item_type = 65 value_kind = 3
    14. 总计

    - 总结算电量、总结算电价、总结算电费
    - 取值: item_type = 1 value_kind对应分别为1、2、3

    15. 现货零售费用

    - 现货零售费用
    - 取值: item_type = 71 value_kind = 3

    16. 售电公司应得费用
        - 售电公司应得费用
        - 取值: item_type = 75 value_kind = 3
```